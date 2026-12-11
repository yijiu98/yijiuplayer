#include "icons.h"

#include <QApplication>
#include <QFile>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QSvgRenderer>

static void ensureResourcesInitialized()
{
    // 资源文件编译在静态库 yijiuplayer_core 中，显式引用 qInitResources_resources
    // 可防止链接器因未引用符号而丢弃 qrc_resources.cpp.o。
    static const bool initialized = [] {
        Q_INIT_RESOURCE(resources);
        return true;
    }();
    (void)initialized;
}

namespace {

QString resourcePath(Icons::Name name)
{
    switch (name) {
    case Icons::Name::Play:           return QStringLiteral(":/icons/play.svg");
    case Icons::Name::Pause:          return QStringLiteral(":/icons/pause.svg");
    case Icons::Name::Previous:       return QStringLiteral(":/icons/previous.svg");
    case Icons::Name::Next:           return QStringLiteral(":/icons/next.svg");
    case Icons::Name::Volume:         return QStringLiteral(":/icons/volume.svg");
    case Icons::Name::Muted:          return QStringLiteral(":/icons/muted.svg");
    case Icons::Name::Fullscreen:     return QStringLiteral(":/icons/fullscreen.svg");
    case Icons::Name::ExitFullscreen: return QStringLiteral(":/icons/exit-fullscreen.svg");
    case Icons::Name::Pin:
    case Icons::Name::PinFilled:      return QStringLiteral(":/icons/pin.svg");
    case Icons::Name::Mini:           return QStringLiteral(":/icons/mini.svg");
    case Icons::Name::Lock:           return QStringLiteral(":/icons/lock.svg");
    case Icons::Name::Unlock:         return QStringLiteral(":/icons/unlock.svg");
    case Icons::Name::Folder:         return QStringLiteral(":/icons/folder.svg");
    case Icons::Name::Video:          return QStringLiteral(":/icons/video.svg");
    case Icons::Name::Add:            return QStringLiteral(":/icons/add.svg");
    case Icons::Name::More:           return QStringLiteral(":/icons/more.svg");
    case Icons::Name::Back:           return QStringLiteral(":/icons/back.svg");
    case Icons::Name::Close:          return QStringLiteral(":/icons/close.svg");
    }
    return {};
}

// 媒体控制与文件夹在原始 Lucide 描边基础上做局部实心化，小尺寸下更清晰。
// 保留 res/icons/ 中的上游 SVG 原文件不变，方便日后直接替换或新增图标。
QByteArray preparedSvg(Icons::Name name)
{
    QFile file(resourcePath(name));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QByteArray svg = file.readAll();

    switch (name) {
    case Icons::Name::Play:
    case Icons::Name::Previous:
    case Icons::Name::Next:
        svg.replace("<polygon ", "<polygon fill=\"currentColor\" ");
        break;
    case Icons::Name::Pause:
        svg.replace("<rect ", "<rect fill=\"currentColor\" ");
        break;
    case Icons::Name::PinFilled:
        svg.replace("<path d=\"M9 10.76", "<path fill=\"currentColor\" d=\"M9 10.76");
        break;
    case Icons::Name::Folder:
        svg.replace("<path ", "<path fill=\"currentColor\" fill-opacity=\"0.22\" ");
        break;
    default:
        break;
    }
    return svg;
}

const QByteArray &svgTemplate(Icons::Name name)
{
    ensureResourcesInitialized();
    static QHash<Icons::Name, QByteArray> cache;
    auto it = cache.find(name);
    if (it == cache.end())
        it = cache.insert(name, preparedSvg(name));
    return it.value();
}

// 使用 QtSvg 渲染 Lucide 矢量图标，并按当前调色板/状态替换 currentColor。
class SvgIconEngine : public QIconEngine
{
public:
    SvgIconEngine(Icons::Name name, const QColor &color)
        : m_name(name)
        , m_color(color)
    {
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode,
               QIcon::State) override
    {
        if (rect.isEmpty())
            return;
        const QByteArray &templ = svgTemplate(m_name);
        if (templ.isEmpty())
            return;

        QColor color = (mode == QIcon::Selected) ? QColor(255, 255, 255) : m_color;
        const int alpha = (mode == QIcon::Disabled) ? 110 : color.alpha();
        color.setAlpha(255);

        QByteArray svg = templ;
        svg.replace("currentColor", color.name().toLatin1());
        if (alpha < 255) {
            const QByteArray opacity = QByteArray::number(alpha / 255.0, 'f', 3);
            svg.replace("<svg ", "<svg stroke-opacity=\"" + opacity
                        + "\" fill-opacity=\"" + opacity + "\" ");
        }

        QSvgRenderer renderer(svg);
        if (!renderer.isValid())
            return;

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(painter, QRectF(rect));
        painter->restore();
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state,
                         qreal scale) override
    {
        const QSize physical = (QSizeF(size) * scale).toSize();
        QPixmap pm(physical);
        pm.setDevicePixelRatio(scale);
        // Qt 6 基类 QIconEngine::pixmap() 创建的 QPixmap 不清零，
        // QStyleSheetStyle 绘制按钮时会直接采样其中的脏像素（黑底/彩色噪点）。
        pm.fill(Qt::transparent);
        if (physical.isEmpty())
            return pm;
        QPainter painter(&pm);
        painter.setRenderHint(QPainter::Antialiasing, true);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return pm;
    }

    QIconEngine *clone() const override { return new SvgIconEngine(*this); }

    QString key() const override
    {
        return QStringLiteral("yijiu-svg-%1-%2-%3")
            .arg(static_cast<int>(m_name)).arg(m_color.name()).arg(m_color.alpha());
    }

private:
    Icons::Name m_name;
    QColor m_color;
};

} // namespace

QIcon Icons::icon(Name name, const QColor &color)
{
    const QColor effective = color.isValid()
        ? color : QApplication::palette().color(QPalette::ButtonText);
    return QIcon(new SvgIconEngine(name, effective));
}

QIcon Icons::icon(Name name)
{
    return icon(name, QApplication::palette().color(QPalette::ButtonText));
}
