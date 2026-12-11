#include "mpvwidget.h"
#include "mpvcontroller.h"

#include <mpv/render.h>
#include <mpv/render_gl.h>

#include <QOpenGLContext>
#include <QOpenGLFunctions>

MpvWidget::MpvWidget(QWidget *parent)
    : QOpenGLWidget(parent)
    , m_controller(new MpvController(this))
{
}

MpvWidget::~MpvWidget()
{
    if (m_mpvGl) {
        makeCurrent();
        mpv_render_context_set_update_callback(m_mpvGl, nullptr, nullptr);
        mpv_render_context_free(m_mpvGl);
        doneCurrent();
    }
}

void *MpvWidget::getProcAddress(void *ctx, const char *name)
{
    auto *w = static_cast<MpvWidget *>(ctx);
    QOpenGLContext *gl = w ? w->context() : nullptr;
    if (!gl)
        return nullptr;
    return reinterpret_cast<void *>(gl->getProcAddress(QByteArray(name)));
}

void MpvWidget::onMpvUpdate(void *ctx)
{
    QMetaObject::invokeMethod(static_cast<MpvWidget *>(ctx), "onFrameReady", Qt::QueuedConnection);
}

void MpvWidget::onFrameReady()
{
    update();
}

void MpvWidget::initializeGL()
{
    if (m_mpvGl)
        return;

    // mpv 0.40+ 的 mpv_opengl_init_params 只有 get_proc_address 和 ctx 两个字段
    mpv_opengl_init_params glInitParams{&MpvWidget::getProcAddress, this};
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, (void *)MPV_RENDER_API_TYPE_OPENGL},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInitParams},
        {MPV_RENDER_PARAM_INVALID}
    };
    if (mpv_render_context_create(&m_mpvGl, m_controller->handle(), params) < 0)
        qFatal("MpvWidget: failed to create mpv render context");

    mpv_render_context_set_update_callback(m_mpvGl, &MpvWidget::onMpvUpdate, this);
}

void MpvWidget::paintGL()
{
    auto *f = QOpenGLContext::currentContext() ? QOpenGLContext::currentContext()->functions() : nullptr;
    if (f) {
        f->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        f->glClear(GL_COLOR_BUFFER_BIT);
    }

    if (!m_mpvGl)
        return;

    const qreal dpr = devicePixelRatioF();
    mpv_opengl_fbo fbo{
        static_cast<int>(defaultFramebufferObject()),
        static_cast<int>(width() * dpr),
        static_cast<int>(height() * dpr),
        0
    };
    int flipY = 1;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
        {MPV_RENDER_PARAM_FLIP_Y, &flipY},
        {MPV_RENDER_PARAM_INVALID}
    };
    mpv_render_context_render(m_mpvGl, params);
}
