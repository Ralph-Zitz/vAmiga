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
#include "Mice.h"
#include "Preferences.h"
#include "RtgPicture.h"
#include <algorithm>
#include <numeric>

/* Draws the emulator texture. Runs on the render thread.
 *
 * Like in the macOS app, the long frame and the short frame are kept in two
 * textures. A chain of compute shaders merges them into a picture with four
 * times as many lines and applies the effects. The result is then drawn.
 *
 * If a graphics card drives the monitor, its picture is shown instead. The effects
 * imitate an old TV set, so they are not applied to it.
 */
class DisplayRenderer : public QQuickRhiItemRenderer {

    static constexpr int width = int(vamiga::Tex::width);
    static constexpr int height = int(vamiga::Tex::height);

    struct VertexUniforms {
        float correction[16];
        float rect[4];
    };
    struct FragmentUniforms {
        float disalignment[2];
        float dimming;
        qint32 bloom;
        float bloomBrightness, bloomWeight;
        qint32 scanlineDistance;
        float scanlineBrightness, scanlineWeight;
        qint32 dotMask;
        float padding[2];
    };

    std::shared_ptr<DisplayStats> stats;
    std::shared_ptr<vamiga::VAmiga> emu;        // Keeps the pixels alive
    std::shared_ptr<FrameSource> source;
    QRectF textureRect;

    QRhi *rhi = nullptr;
    std::unique_ptr<QRhiTexture> fields[2], xray[2], mask;
    std::unique_ptr<QRhiSampler> nearest, linear;
    std::unique_ptr<QRhiBuffer> vertexUniforms, fragmentUniforms;
    std::unique_ptr<QRhiShaderResourceBindings> screenBindings;
    std::unique_ptr<QRhiGraphicsPipeline> screenPipeline;

    Effects effects;
    EffectChain chain;
    EffectChain::Merge merge;
    RtgPicture rtgPicture;
    bool rtg = false;                       // The graphics card drives the monitor
    QSize rtgSize;                          // What the GUI thread has been told
    bool rebuild = true;                    // The effects have changed
    bool paused = false;
    int flickerCount = 0;                   // Redraws with the flicker effect

    long lastFrame = -1;
    bool configured = false;                // The uniforms are up to date
    int idleFrames = 0;                     // Redraws without a new frame
    QElapsedTimer clock;

    // Screenshots
    AmigaScreen::Source requested = AmigaScreen::None;
    QRhiReadbackResult readback;
    QPointer<AmigaScreen> receiver;         // Only to be used on the GUI thread

public:

    explicit DisplayRenderer(std::shared_ptr<DisplayStats> s) : stats(std::move(s)) { }

private:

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

        const auto newField = [&](QSize size) {
            auto *result = rhi->newTexture(QRhiTexture::RGBA8, size);
            result->create();
            return result;
        };
        for (auto &field : fields) field.reset(newField({ width, height }));
        for (auto &field : xray) field.reset(newField({ 1, 1 }));

        const auto sampler = [&](QRhiSampler::Filter filter) {
            auto *result = rhi->newSampler(filter, filter, QRhiSampler::None,
                                           QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
            result->create();
            return result;
        };
        nearest.reset(sampler(QRhiSampler::Nearest));
        linear.reset(sampler(QRhiSampler::Linear));

        const auto uniformBuffer = [&](quint32 size) {
            auto *result = rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, size);
            result->create();
            return result;
        };
        vertexUniforms.reset(uniformBuffer(sizeof(VertexUniforms)));
        fragmentUniforms.reset(uniformBuffer(sizeof(FragmentUniforms)));

        // All of the old resources are gone
        chain = EffectChain();
        buildEffects();
        rtgPicture.build(rhi, renderTarget());

        screenPipeline.reset(rhi->newGraphicsPipeline());
        screenPipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
        screenPipeline->setShaderStages({
            { QRhiShaderStage::Vertex, EffectChain::shader("screen.vert") },
            { QRhiShaderStage::Fragment, EffectChain::shader("screen.frag") }
        });
        screenPipeline->setVertexInputLayout({});
        screenPipeline->setSampleCount(renderTarget()->sampleCount());
        screenPipeline->setShaderResourceBindings(screenBindings.get());
        screenPipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
        if (!screenPipeline->create()) qFatal("Failed to create the render pipeline");
    }

    // Creates everything that depends on the chosen effects
    void buildEffects()
    {
        using Binding = QRhiShaderResourceBinding;

        // The X-ray textures are rarely needed
        const QSize size = effects.xray ? QSize(width, height) : QSize(1, 1);
        for (auto &texture : xray) {
            if (texture->pixelSize() == size) continue;
            texture->setPixelSize(size);
            texture->create();
        }
        chain.build(rhi, { { fields[0].get(), fields[1].get() }, { xray[0].get(), xray[1].get() } }, effects);

        const QSize maskSize = EffectChain::dotMask(effects.dotMask, effects.dotMaskBrightness).size();
        mask.reset(rhi->newTexture(QRhiTexture::RGBA8, maskSize));
        mask->create();

        // Like in the macOS app, pixels have soft edges if the blur effect is on
        auto *sampler = effects.blur ? linear.get() : nearest.get();
        auto *bloom = chain.bloom() ? chain.bloom() : chain.output();

        // The pipeline remains valid, because the layout is always the same
        screenBindings.reset(rhi->newShaderResourceBindings());
        screenBindings->setBindings({
            Binding::uniformBuffer(0, Binding::VertexStage, vertexUniforms.get()),
            Binding::sampledTexture(1, Binding::FragmentStage, chain.output(), sampler),
            Binding::sampledTexture(2, Binding::FragmentStage, bloom, sampler),
            Binding::sampledTexture(3, Binding::FragmentStage, mask.get(), nearest.get()),
            Binding::uniformBuffer(4, Binding::FragmentStage, fragmentUniforms.get())
        });
        screenBindings->create();
        rebuild = false;
        configured = false;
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
        if (const auto request = screen->takeTextureRequest()) requested = request;
        receiver = screen;
        source = machine ? machine->frameSource() : nullptr;
        if (const auto core = machine ? machine->core() : nullptr; emu != core) {
            emu = core;
            rtgPicture.build(rhi, renderTarget());
        }
        textureRect = machine ? machine->property("textureRect").toRectF() : QRectF();
        paused = machine && machine->paused();
        if (effects != screen->effects()) {
            effects = screen->effects();
            rebuild = true;
        }
        configured = false;
        idleFrames = 0;
    }

    void render(QRhiCommandBuffer *cb) override
    {
        bool fresh = false;
        long gap = 0;

        if (rebuild) buildEffects();

        if (const bool active = emu && emu->rtgCard.isActive(); rtg != active) {
            rtg = active;
            configured = false;
        }

        // The native picture sets the pace of the emulator, even if it isn't shown
        if (source) fresh = source->next([&](const Frame &frame) {

            gap = lastFrame < 0 ? 0 : frame.nr - lastFrame - 1;
            lastFrame = frame.nr;
            if (rtg) return;

            /* Hand the frame over to the GPU. The pixels are not copied into the
             * batch, so it must be submitted before this function returns.
             */
            auto *batch = rhi->nextResourceUpdateBatch();
            upload(batch, fields[frame.lof ? 0 : 1].get(), frame.pixels);
            if (effects.xray) upload(batch, xray[frame.lof ? 0 : 1].get(), frame.xray);
            cb->resourceUpdate(batch);

            merge.weave = frame.lof != frame.prevlof;
            merge.current = frame.lof ? 0 : 1;
        });
        if (rtg) renderCard(cb); else renderNative(cb, fresh);
        reportPicture();

        if (requested) readTexture(cb, std::exchange(requested, AmigaScreen::None));
        measure(cb, fresh, gap);

        /* Keep going with the next VSYNC. If the machine is paused, stop after some
         * redraws (which are needed to complete a screenshot). The next call of
         * synchronize() starts over.
         */
        idleFrames = fresh ? 0 : idleFrames + 1;
        if (idleFrames < 30 || (source && source->isActive())) update();
    }

    void renderCard(QRhiCommandBuffer *cb)
    {
        if (!rtgPicture.update(cb, *emu) && configured) return;
        rtgPicture.draw(cb, renderTarget(), paused);
        configured = true;
    }

    // Tells the GUI about the size of the picture, because it determines the aspect ratio
    void reportPicture()
    {
        const QSize size = rtg ? rtgPicture.squareSize() : QSize();
        if (size == rtgSize) return;
        rtgSize = size;
        QMetaObject::invokeMethod(qApp, [screen = receiver, size] {
            if (screen) screen->setCardPicture(size);
        }, Qt::QueuedConnection);
    }

    void renderNative(QRhiCommandBuffer *cb, bool fresh)
    {
        QRhiResourceUpdateBatch *updates = nullptr;

        /* Darken the two fields of an interlaced picture in turns. Like in the macOS
         * app, this happens at the pace of the monitor. The picture stands still in
         * pause mode.
         */
        const bool jitter = merge.weave && effects.flickerFixer && effects.flickerJitter > 0;
        const bool flicker = jitter && source && source->isActive();
        if (flicker) {
            const float weight = 1.0f - effects.flickerJitter;
            const bool first = flickerCount++ % 4 < 2;
            merge.longScale = first ? weight : 1.0f;
            merge.shortScale = first ? 1.0f : weight;
        } else if (!jitter) {
            merge.longScale = merge.shortScale = 1.0f;
        }

        // The merged picture is still there if nothing has changed
        if (fresh || flicker || !configured) {

            if (!configured) {
                updates = rhi->nextResourceUpdateBatch();
                updateUniforms(updates);
                configured = true;
            }
            merge.xray = effects.xray;
            merge.xrayFgWeight = effects.xrayFgWeight;
            merge.xrayBgWeight = effects.xrayBgWeight;
            chain.run(cb, merge);

            const QSize size = renderTarget()->pixelSize();
            cb->beginPass(renderTarget(), Qt::black, { 1.0f, 0 }, updates);
            cb->setGraphicsPipeline(screenPipeline.get());
            cb->setViewport({ 0, 0, float(size.width()), float(size.height()) });
            cb->setShaderResources(screenBindings.get());
            cb->draw(4);
            cb->endPass();
        }
    }

    void upload(QRhiResourceUpdateBatch *batch, QRhiTexture *target, const std::uint32_t *texels)
    {
        const auto *pixels = reinterpret_cast<const char *>(texels);
        constexpr qsizetype size = width * height * 4;

        // The OpenGL backend reads the pixels later, at the end of the frame
        const bool copy = rhi->backend() == QRhi::OpenGLES2;
        const QRhiTextureSubresourceUploadDescription data(
            copy ? QByteArray(pixels, size) : QByteArray::fromRawData(pixels, size));
        batch->uploadTexture(target, QRhiTextureUploadEntry(0, 0, data));
    }

    void updateUniforms(QRhiResourceUpdateBatch *updates)
    {
        VertexUniforms vertex;
        const QMatrix4x4 correction = rhi->clipSpaceCorrMatrix();
        std::copy_n(correction.constData(), 16, vertex.correction);
        vertex.rect[0] = float(textureRect.x());
        vertex.rect[1] = float(textureRect.y());
        vertex.rect[2] = float(textureRect.width());
        vertex.rect[3] = float(textureRect.height());
        updates->updateDynamicBuffer(vertexUniforms.get(), 0, sizeof(vertex), &vertex);

        FragmentUniforms fragment = {};
        fragment.disalignment[0] = effects.disalignmentH;
        fragment.disalignment[1] = effects.disalignmentV;
        fragment.dimming = paused ? 0.5f : 1.0f;
        fragment.bloom = effects.bloom;
        fragment.bloomBrightness = effects.bloomBrightness;
        fragment.bloomWeight = effects.bloomWeight;
        fragment.scanlineDistance = effects.scanlines == 2 ? renderTarget()->pixelSize().height() / 256 : 0;
        fragment.scanlineBrightness = effects.scanlineBrightness;
        fragment.scanlineWeight = effects.scanlineWeight;
        fragment.dotMask = effects.dotMask;
        updates->updateDynamicBuffer(fragmentUniforms.get(), 0, sizeof(fragment), &fragment);
        updates->uploadTexture(mask.get(), EffectChain::dotMask(effects.dotMask, effects.dotMaskBrightness));
    }

    void readTexture(QRhiCommandBuffer *cb, AmigaScreen::Source kind)
    {
        /* The result arrives some frames later. Don't wait for the next call
         * of synchronize() to deliver it, because this may take forever.
         */
        auto *texture = rtg ? rtgPicture.texture() : kind == AmigaScreen::Upscaled ? chain.upscaled() : chain.merged();
        if (!texture) return;

        // Pictures of the graphics card are saved with square pixels
        const QSize square = rtg ? rtgPicture.squareSize() : QSize();
        readback.completed = [this, square] {
            const auto size = readback.pixelSize;
            QImage image = QImage(reinterpret_cast<const uchar *>(readback.data.constData()),
                                  size.width(), size.height(), QImage::Format_RGBX8888).copy();
            if (!square.isEmpty() && square != size) image = image.scaled(square);
            readback.data.clear();
            QMetaObject::invokeMethod(qApp, [screen = receiver, image, card = !square.isEmpty()] {
                if (screen) screen->textureReceived(image, card);
            }, Qt::QueuedConnection);
        };
        auto *batch = rhi->nextResourceUpdateBatch();
        batch->readBackTexture(QRhiReadbackDescription(texture), &readback);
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

        const QPointF delta = scaledMovement(dx, dy);
        if (m_machine->moveMouse(delta.x(), delta.y())) mouseShaken();
    });
    connect(&Mice::instance(), &Mice::moved, this, [this](int slot, qreal dx, qreal dy) {

        if (!m_machine || !mouseGrabbed() || width() <= 0 || height() <= 0) return;
        const QPointF delta = scaledMovement(dx, dy);
        if (m_machine->moveMouse(delta.x(), delta.y(), slot)) mouseShaken();
    });
    connect(&Mice::instance(), &Mice::button, this, [this](int slot, Qt::MouseButton button, bool down) {
        if (m_machine && mouseGrabbed()) m_machine->mouseButton(button, down, slot);
    });
    connect(&Mice::instance(), &Mice::devicesChanged, this, &AmigaScreen::captureMice);
    connect(&lock, &PointerLock::unlocked, this, [this] {
        captureMice();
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

        connect(machine, &Machine::optionsChanged, this, &AmigaScreen::updateEffects);
        connect(machine, &Machine::gameDevicesChanged, this, &AmigaScreen::captureMice);
        updateEffects();
        reportSize();
    }
    Q_EMIT machineChanged();
    update();
}

void
AmigaScreen::updateEffects()
{
    const auto current = Effects::read(*m_machine->core());
    if (current == m_effects) return;
    m_effects = current;
    update();
}

void
AmigaScreen::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickRhiItem::geometryChange(newGeometry, oldGeometry);
    reportSize();
}

void
AmigaScreen::reportSize()
{
    const qreal ratio = window() ? window()->effectiveDevicePixelRatio() : 1;
    const QSize size = (QSizeF(width(), height()) * ratio).toSize();
    if (m_machine && !size.isEmpty()) m_machine->setDisplaySize(size);
}

QQuickRhiItemRenderer *
AmigaScreen::createRenderer()
{
    return new DisplayRenderer(stats);
}

void
AmigaScreen::setCardPicture(const QSize &size)
{
    if (m_cardPicture == size) return;
    m_cardPicture = size;
    Q_EMIT cardPictureChanged();
}

double
AmigaScreen::aspect() const
{
    return m_cardPicture.isEmpty() ? 4.0 / 3.0 : double(m_cardPicture.width()) / m_cardPicture.height();
}

// Makes the speed of the mouse independent of the window size
QPointF
AmigaScreen::scaledMovement(qreal dx, qreal dy) const
{
    const QSizeF area = m_cardPicture.isEmpty() ? QSizeF(800, 600) : QSizeF(m_cardPicture);
    return { dx * area.width() / width(), dy * area.height() / height() };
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
    captureMice();
    Q_EMIT mouseGrabbedChanged();
}

// Mice that are assigned to a port on their own are read directly
void
AmigaScreen::captureMice()
{
    if (mouseGrabbed() && m_machine) {
        Mice::instance().capture({ m_machine->gameDevice1(), m_machine->gameDevice2() });
        capturing = true;
    } else if (capturing) {
        Mice::instance().capture({});
        capturing = false;

        // No button must stay down
        if (m_machine) m_machine->releaseMice();
    }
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
    if (const int source = Preferences::instance().number("Cap.ScreenshotSource"); source != 2) {
        requestedTexture = source == 1 ? Upscaled : Emulator;
        update();
        return;
    }

    // Take a picture of what is shown in the window
    const auto result = grabToImage();
    if (!result) { Q_EMIT screenshotFailed(tr("The window is not visible.")); return; }
    connect(result.get(), &QQuickItemGrabResult::ready, this, [this, result] { saveScreenshot(result->image()); });
}

void
AmigaScreen::textureReceived(const QImage &image, bool card)
{
    const auto &prefs = Preferences::instance();
    const int cutout = prefs.number("Cap.ScreenshotCutout");
    QRect area;

    if (cutout == 3) {

        // Cut out a centered rectangle of the requested size
        const QSize size = QSize(prefs.number("Cap.ScreenshotWidth"), prefs.number("Cap.ScreenshotHeight"))
            .boundedTo(image.size()).expandedTo({ 1, 1 });
        area = QRect(QPoint((image.width() - size.width()) / 2, (image.height() - size.height()) / 2), size);

    } else if (m_machine && !card) {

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
