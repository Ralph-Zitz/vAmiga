// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "AmigaScreen.h"
#include <QGuiApplication>
#include <QPointer>
#include <QElapsedTimer>
#include <QFile>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <rhi/qrhi.h>
#include "VAmiga.h"
#include "FrameSource.h"
#include "ImageFile.h"
#include "PointerLock.h"
#include "Preferences.h"
#include <algorithm>
#include <numeric>

/* Draws the emulator texture. Runs on the render thread.
 *
 * Like in the macOS app, the long frame and the short frame are kept in two
 * textures. A compute shader merges them into a picture with four times as
 * many lines, which is then drawn. The effects of the macOS app (upscalers,
 * scanlines, ...) plug in between these two steps.
 */
class DisplayRenderer : public QQuickRhiItemRenderer {

    static constexpr int width = int(vamiga::Tex::width);
    static constexpr int height = int(vamiga::Tex::height);
    static constexpr int localSize = 8;     // Workgroup size in merge.comp

    struct MergeUniforms {
        qint32 weave;                       // 1 = interlace, 0 = use one field only
        qint32 current;                     // The field to use: 0 = long, 1 = short
        float longScale, shortScale;
    };
    struct ScreenUniforms {
        float correction[16];
        float rect[4];
    };

    std::shared_ptr<DisplayStats> stats;
    std::shared_ptr<vamiga::VAmiga> emu;        // Keeps the pixels alive
    std::shared_ptr<FrameSource> source;
    QRectF textureRect;

    QRhi *rhi = nullptr;
    std::unique_ptr<QRhiTexture> fields[2], merged;
    std::unique_ptr<QRhiSampler> nearest, linear;
    std::unique_ptr<QRhiBuffer> mergeUniforms, screenUniforms;
    std::unique_ptr<QRhiShaderResourceBindings> mergeBindings, screenBindings;
    std::unique_ptr<QRhiComputePipeline> mergePipeline;
    std::unique_ptr<QRhiGraphicsPipeline> screenPipeline;

    long lastFrame = -1;
    MergeUniforms merge { 0, 0, 1.0f, 1.0f };
    bool configured = false;                // The uniforms are up to date
    int idleFrames = 0;                     // Redraws without a new frame
    QElapsedTimer clock;

    // Screenshots
    bool textureRequested = false;
    QRhiReadbackResult readback;
    QPointer<AmigaScreen> receiver;         // Only to be used on the GUI thread

public:

    explicit DisplayRenderer(std::shared_ptr<DisplayStats> s) : stats(std::move(s)) { }

private:

    static QShader shader(const QString &name)
    {
        QFile file(":/shaders/" + name + ".qsb");
        if (!file.open(QIODevice::ReadOnly)) qFatal("Missing shader: %s", qPrintable(name));
        return QShader::fromSerialized(file.readAll());
    }

    void initialize(QRhiCommandBuffer *) override
    {
        if (rhi == this->QQuickRhiItemRenderer::rhi() && screenPipeline) return;
        rhi = this->QQuickRhiItemRenderer::rhi();
        screenPipeline.reset();

        {   const auto info = rhi->driverInfo();
            QMutexLocker guard(&stats->mutex);
            stats->device = QString::fromUtf8(info.deviceName);
            stats->backend = QString::fromLatin1(rhi->backendName());
            stats->software = info.deviceType == QRhiDriverInfo::CpuDevice
                || stats->device.contains("llvmpipe") || stats->device.contains("softpipe");
        }
        if (!rhi->isFeatureSupported(QRhi::Compute)) {
            qFatal("The graphics driver does not support compute shaders");
        }

        for (auto &field : fields) {
            field.reset(rhi->newTexture(QRhiTexture::RGBA8, QSize(width, height)));
            field->create();
        }
        merged.reset(rhi->newTexture(QRhiTexture::RGBA8, QSize(width, 4 * height), 1,
                                     QRhiTexture::UsedWithLoadStore | QRhiTexture::UsedAsTransferSource));
        merged->create();
        configured = false;

        const auto sampler = [&](QRhiSampler::Filter filter) {
            auto *result = rhi->newSampler(filter, filter, QRhiSampler::None,
                                           QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
            result->create();
            return result;
        };
        nearest.reset(sampler(QRhiSampler::Nearest));
        linear.reset(sampler(QRhiSampler::Linear));

        mergeUniforms.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(MergeUniforms)));
        mergeUniforms->create();
        screenUniforms.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(ScreenUniforms)));
        screenUniforms->create();

        using Binding = QRhiShaderResourceBinding;

        mergeBindings.reset(rhi->newShaderResourceBindings());
        mergeBindings->setBindings({
            Binding::sampledTexture(0, Binding::ComputeStage, fields[0].get(), nearest.get()),
            Binding::sampledTexture(1, Binding::ComputeStage, fields[1].get(), nearest.get()),
            Binding::imageStore(2, Binding::ComputeStage, merged.get(), 0),
            Binding::uniformBuffer(3, Binding::ComputeStage, mergeUniforms.get())
        });
        mergeBindings->create();
        mergePipeline.reset(rhi->newComputePipeline());
        mergePipeline->setShaderResourceBindings(mergeBindings.get());
        mergePipeline->setShaderStage({ QRhiShaderStage::Compute, shader("merge.comp") });
        if (!mergePipeline->create()) qFatal("Failed to create the compute pipeline");

        screenBindings.reset(rhi->newShaderResourceBindings());
        screenBindings->setBindings({
            Binding::uniformBuffer(0, Binding::VertexStage, screenUniforms.get()),
            Binding::sampledTexture(1, Binding::FragmentStage, merged.get(), linear.get())
        });
        screenBindings->create();
        screenPipeline.reset(rhi->newGraphicsPipeline());
        screenPipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
        screenPipeline->setShaderStages({
            { QRhiShaderStage::Vertex, shader("screen.vert") },
            { QRhiShaderStage::Fragment, shader("screen.frag") }
        });
        screenPipeline->setVertexInputLayout({});
        screenPipeline->setSampleCount(renderTarget()->sampleCount());
        screenPipeline->setShaderResourceBindings(screenBindings.get());
        screenPipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
        if (!screenPipeline->create()) qFatal("Failed to create the render pipeline");
    }

    void synchronize(QQuickRhiItem *item) override
    {
        auto *screen = static_cast<AmigaScreen *>(item);
        auto *machine = screen->machine();

        // The GUI thread is blocked here, so it has to be notified later
        QMetaObject::invokeMethod(screen, [screen, name = stats->device + " (" + stats->backend + ")",
                                           software = stats->software] {
            screen->setGpu(name, software);
        }, Qt::QueuedConnection);
        if (screen->takeTextureRequest()) textureRequested = true;
        receiver = screen;
        source = machine ? machine->frameSource() : nullptr;
        emu = machine ? machine->core() : nullptr;
        textureRect = machine ? machine->property("textureRect").toRectF() : QRectF();
        configured = false;
        idleFrames = 0;
    }

    void render(QRhiCommandBuffer *cb) override
    {
        QRhiResourceUpdateBatch *updates = nullptr;
        bool fresh = false;
        long gap = 0;

        if (source) fresh = source->next([&](const Frame &frame) {

            /* Hand the frame over to the GPU. The pixels are not copied into the
             * batch, so it must be submitted before this function returns.
             */
            auto *upload = rhi->nextResourceUpdateBatch();
            const auto *pixels = reinterpret_cast<const char *>(frame.pixels);
            constexpr qsizetype size = width * height * 4;

            // The OpenGL backend reads the pixels later, at the end of the frame
            const bool copy = rhi->backend() == QRhi::OpenGLES2;
            const QRhiTextureSubresourceUploadDescription data(
                copy ? QByteArray(pixels, size) : QByteArray::fromRawData(pixels, size));
            upload->uploadTexture(fields[frame.lof ? 0 : 1].get(), QRhiTextureUploadEntry(0, 0, data));
            merge.weave = frame.lof != frame.prevlof;
            merge.current = frame.lof ? 0 : 1;
            upload->updateDynamicBuffer(mergeUniforms.get(), 0, sizeof(merge), &merge);
            cb->resourceUpdate(upload);

            gap = lastFrame < 0 ? 0 : frame.nr - lastFrame - 1;
            lastFrame = frame.nr;
        });

        // The merged picture is still there if nothing has changed
        if (fresh || !configured) {

            if (!configured) {
                updates = rhi->nextResourceUpdateBatch();
                updateUniforms(updates);
                configured = true;
            }
            cb->beginComputePass(updates);
            cb->setComputePipeline(mergePipeline.get());
            cb->setShaderResources();
            cb->dispatch((width + localSize - 1) / localSize, (4 * height + localSize - 1) / localSize, 1);
            cb->endComputePass();

            const QSize size = renderTarget()->pixelSize();
            cb->beginPass(renderTarget(), Qt::black, { 1.0f, 0 });
            cb->setGraphicsPipeline(screenPipeline.get());
            cb->setViewport({ 0, 0, float(size.width()), float(size.height()) });
            cb->setShaderResources();
            cb->draw(4);
            cb->endPass();
        }
        if (std::exchange(textureRequested, false)) readTexture(cb);
        measure(cb, fresh, gap);

        /* Keep going with the next VSYNC. If the machine is paused, stop after some
         * redraws (which are needed to complete a screenshot). The next call of
         * synchronize() starts over.
         */
        idleFrames = fresh ? 0 : idleFrames + 1;
        if (idleFrames < 30 || (source && source->isActive())) update();
    }

    void updateUniforms(QRhiResourceUpdateBatch *updates)
    {
        ScreenUniforms screen;
        const QMatrix4x4 correction = rhi->clipSpaceCorrMatrix();
        std::copy_n(correction.constData(), 16, screen.correction);
        screen.rect[0] = float(textureRect.x());
        screen.rect[1] = float(textureRect.y());
        screen.rect[2] = float(textureRect.width());
        screen.rect[3] = float(textureRect.height());
        updates->updateDynamicBuffer(screenUniforms.get(), 0, sizeof(screen), &screen);
        updates->updateDynamicBuffer(mergeUniforms.get(), 0, sizeof(merge), &merge);
    }

    void readTexture(QRhiCommandBuffer *cb)
    {
        /* The result arrives some frames later. Don't wait for the next call
         * of synchronize() to deliver it, because this may take forever.
         */
        readback.completed = [this] {
            const auto size = readback.pixelSize;
            const QImage image = QImage(reinterpret_cast<const uchar *>(readback.data.constData()),
                                        size.width(), size.height(), QImage::Format_RGBX8888).copy();
            readback.data.clear();
            QMetaObject::invokeMethod(qApp, [screen = receiver, image] {
                if (screen) screen->textureReceived(image);
            }, Qt::QueuedConnection);
        };
        auto *batch = rhi->nextResourceUpdateBatch();
        batch->readBackTexture(QRhiReadbackDescription(merged.get()), &readback);
        cb->resourceUpdate(batch);
    }

    void measure(QRhiCommandBuffer *cb, bool fresh, long gap)
    {
        QMutexLocker guard(&stats->mutex);
        stats->frames++;

        if (clock.isValid() && stats->intervals.size() < 100000) {
            stats->intervals.append(float(clock.nsecsElapsed()) / 1e6f);
            if (const double time = cb->lastCompletedGpuTime(); time > 0) stats->gpuTimes.append(float(time * 1000));
        }
        clock.start();
        if (fresh) stats->uploaded++; else stats->repeated++;
        if (gap > 0) stats->skipped += gap;
    }
};

AmigaScreen::AmigaScreen(QQuickItem *parent) : QQuickRhiItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setAcceptHoverEvents(true);
    setFlag(ItemIsFocusScope, false);

    auto &lock = PointerLock::instance();

    connect(&lock, &PointerLock::moved, this, [this](qreal dx, qreal dy) {

        if (!m_machine || !mouseGrabbed() || width() <= 0 || height() <= 0) return;

        // Make the speed independent of the window size
        if (m_machine->moveMouse(dx * 800.0 / width(), dy * 600.0 / height())) mouseShaken();
    });
    connect(&lock, &PointerLock::unlocked, this, [this] {
        unsetCursor();
        Q_EMIT mouseGrabbedChanged();
    });

    idleTimer.setSingleShot(true);
    idleTimer.setInterval(2000);
    connect(&idleTimer, &QTimer::timeout, this, [this] {
        if (window() && window()->visibility() == QWindow::FullScreen) setCursor(Qt::BlankCursor);
    });
}

void
AmigaScreen::setMachine(Machine *machine)
{
    if (m_machine == machine) return;
    m_machine = machine;
    if (machine) {
        connect(machine, &Machine::textureRectChanged, this, &QQuickItem::update);

        // Redrawing stops in pause mode
        connect(machine, &Machine::stateChanged, this, &QQuickItem::update);
    }
    Q_EMIT machineChanged();
    update();
}

QQuickRhiItemRenderer *
AmigaScreen::createRenderer()
{
    return new DisplayRenderer(stats);
}

void
AmigaScreen::setGpu(const QString &name, bool software)
{
    if (gpu == name && softwareRendering == software) return;
    gpu = name;
    softwareRendering = software;
    Q_EMIT gpuChanged();
}

QVariantMap
AmigaScreen::takeStats()
{
    QMutexLocker guard(&stats->mutex);

    const auto summary = [](QList<float> v) {
        if (v.isEmpty()) return QVariantMap();
        std::sort(v.begin(), v.end());
        const auto at = [&](double p) { return double(v[qsizetype(p * double(v.size() - 1))]); };
        return QVariantMap {
            { "count", int(v.size()) },
            { "mean", std::accumulate(v.begin(), v.end(), 0.0) / double(v.size()) },
            { "median", at(0.5) }, { "p99", at(0.99) }, { "max", at(1.0) }
        };
    };
    QVariantMap result {
        { "device", stats->device }, { "backend", stats->backend }, { "software", stats->software },
        { "frameMs", summary(stats->intervals) }, { "gpuMs", summary(stats->gpuTimes) },
        { "uploaded", stats->uploaded }, { "repeated", stats->repeated }, { "skipped", stats->skipped }
    };
    stats->intervals.clear();
    stats->gpuTimes.clear();
    stats->uploaded = stats->repeated = stats->skipped = 0;
    return result;
}

//
// Grabbing the mouse
//

bool
AmigaScreen::mouseGrabbed() const
{
    return PointerLock::instance().isLockedTo(window());
}

void
AmigaScreen::grabMouse()
{
    if (mouseGrabbed() || !window() || !PointerLock::instance().lock(window())) return;
    forceActiveFocus();
    setCursor(Qt::BlankCursor);
    Q_EMIT mouseGrabbedChanged();
}

void
AmigaScreen::releaseMouse()
{
    if (mouseGrabbed()) PointerLock::instance().unlock();
}

void
AmigaScreen::mouseShaken()
{
    if (Preferences::instance().flag("General.ReleaseMouseByShaking")) releaseMouse();
}

//
// Screenshots
//

void
AmigaScreen::takeScreenshot()
{
    if (Preferences::instance().number("Cap.ScreenshotSource") != 2) {
        textureRequested = true;
        update();
        return;
    }

    // Take a picture of what is shown in the window
    const auto result = grabToImage();
    if (!result) { Q_EMIT screenshotFailed(tr("The window is not visible.")); return; }
    connect(result.get(), &QQuickItemGrabResult::ready, this, [this, result] { saveScreenshot(result->image()); });
}

void
AmigaScreen::textureReceived(const QImage &image)
{
    const auto &prefs = Preferences::instance();
    const int cutout = prefs.number("Cap.ScreenshotCutout");
    QRect area;

    if (cutout == 3) {

        // Cut out a centered rectangle of the requested size
        const QSize size = QSize(prefs.number("Cap.ScreenshotWidth"), prefs.number("Cap.ScreenshotHeight"))
            .boundedTo(image.size()).expandedTo({ 1, 1 });
        area = QRect(QPoint((image.width() - size.width()) / 2, (image.height() - size.height()) / 2), size);

    } else if (m_machine) {

        const QRectF r = m_machine->cutout(cutout);
        area = QRectF(r.x() * image.width(), r.y() * image.height(),
                      r.width() * image.width(), r.height() * image.height()).toRect();
    }
    area = area.intersected(image.rect());
    saveScreenshot(area.isEmpty() ? image : image.copy(area));
}

void
AmigaScreen::saveScreenshot(const QImage &image)
{
    const auto type = ImageType(Preferences::instance().number("Cap.ScreenshotFormat"));
    const QString path = nextScreenshot(type);
    if (saveImage(image, path, type)) {
        Q_EMIT screenshotSaved(QUrl::fromLocalFile(path));
    } else {
        Q_EMIT screenshotFailed(tr("The file %1 could not be written.").arg(path));
    }
}

double
AmigaScreen::measureFps()
{
    QMutexLocker guard(&stats->mutex);
    const double seconds = fpsClock.isValid() ? double(fpsClock.nsecsElapsed()) / 1e9 : 0;
    const double result = seconds > 0 ? double(stats->frames - lastFrames) / seconds : 0;
    lastFrames = stats->frames;
    fpsClock.start();
    return result;
}

//
// Input events
//

bool
AmigaScreen::event(QEvent *event)
{
    /* All keys belong to the Amiga, except for the key combinations used by
     * the menus, which start with Ctrl+Shift or Ctrl+Alt.
     */
    if (event->type() == QEvent::ShortcutOverride) {

        const auto mods = static_cast<QKeyEvent *>(event)->modifiers();
        const bool menu = (mods & Qt::ControlModifier) && (mods & (Qt::ShiftModifier | Qt::AltModifier));
        event->setAccepted(!menu);
        return true;
    }
    return QQuickRhiItem::event(event);
}

void
AmigaScreen::keyPressEvent(QKeyEvent *event)
{
    event->accept();
    if (event->isAutoRepeat() || event->nativeScanCode() < 8) return;

    if (event->key() == Qt::Key_Escape && window() && window()->visibility() == QWindow::FullScreen
        && Preferences::instance().flag("General.FullscreenExitOnEsc")) {
        Q_EMIT exitFullscreenRequested();
        return;
    }

    // XKB codes are Linux key codes plus 8
    if (m_machine) m_machine->hostKey(int(event->nativeScanCode()) - 8, true);
}

void
AmigaScreen::keyReleaseEvent(QKeyEvent *event)
{
    event->accept();
    if (event->isAutoRepeat() || event->nativeScanCode() < 8) return;
    if (m_machine) m_machine->hostKey(int(event->nativeScanCode()) - 8, false);
}

void
AmigaScreen::focusOutEvent(QFocusEvent *event)
{
    if (m_machine) m_machine->releaseAllKeys();
    QQuickRhiItem::focusOutEvent(event);
}

void
AmigaScreen::mousePressEvent(QMouseEvent *event)
{
    forceActiveFocus();

    // The click that grabs the mouse is not passed on
    if (!mouseGrabbed()) {
        if (event->button() == Qt::LeftButton && Preferences::instance().flag("General.RetainMouseByClick")) grabMouse();
    } else if (m_machine) {
        m_machine->mouseButton(event->button(), true);
    }
    event->accept();
}

void
AmigaScreen::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_machine) m_machine->mouseButton(event->button(), false);
    event->accept();
}

void
AmigaScreen::mouseMoveEvent(QMouseEvent *event)
{
    if (mouseGrabbed()) PointerLock::instance().handleMove(event->globalPosition());
}

void
AmigaScreen::cursorMoved()
{
    if (mouseGrabbed()) return;
    unsetCursor();
    idleTimer.start();
}

void
AmigaScreen::hoverEnterEvent(QHoverEvent *event)
{
    if (window() && window()->isActive() && Preferences::instance().flag("General.RetainMouseByEntering")) grabMouse();
    QQuickRhiItem::hoverEnterEvent(event);
}

void
AmigaScreen::hoverMoveEvent(QHoverEvent *event)
{
    cursorMoved();
    if (mouseGrabbed()) PointerLock::instance().handleMove(event->globalPosition());
    QQuickRhiItem::hoverMoveEvent(event);
}
