#ifndef SEEKSLIDER_H
#define SEEKSLIDER_H

#include <QSlider>

// 现代化进度条：
// - 细轨道 + 蓝色已播放填充，悬停/拖动时变粗并显示圆形手柄
// - 点击任意位置直接跳转（而非默认翻页步进）
// - 悬停或拖动时显示对应时间点气泡
class SeekSlider : public QSlider
{
    Q_OBJECT
public:
    explicit SeekSlider(QWidget *parent = nullptr);

    void setDuration(double seconds);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    double valueAtX(qreal x) const;
    void updateHoverTip(const QPoint &globalPos, qreal x);
    static QString formatTime(double seconds);

    double m_duration = 0.0;
    bool m_hovered = false;
    bool m_dragging = false;
    qreal m_hoverX = 0.0;
};

#endif // SEEKSLIDER_H
