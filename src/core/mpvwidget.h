#ifndef MPVWIDGET_H
#define MPVWIDGET_H

#include <QOpenGLWidget>

struct mpv_render_context;
class MpvController;

// 视频渲染控件：QOpenGLWidget + libmpv render API。
// 拥有自己的 MpvController，界面层通过 controller() 操作播放。
class MpvWidget : public QOpenGLWidget
{
    Q_OBJECT
public:
    explicit MpvWidget(QWidget *parent = nullptr);
    ~MpvWidget() override;

    MpvController *controller() const { return m_controller; }

protected:
    void initializeGL() override;
    void paintGL() override;

private slots:
    // mpv 有新帧时的入口。注意必须经由自定义 slot：
    // Qt 6 里 QWidget::update() 不是 slot/Q_INVOKABLE，
    // 跨线程 invokeMethod("update") 会静默失败导致画面卡死。
    void onFrameReady();

private:
    static void *getProcAddress(void *ctx, const char *name);
    static void onMpvUpdate(void *ctx);

    // 注意声明顺序：析构时先 m_mpvGl 后 m_controller，
    // 保证 render context 先于 mpv 实例释放。
    MpvController *m_controller = nullptr;
    mpv_render_context *m_mpvGl = nullptr;
};

#endif // MPVWIDGET_H
