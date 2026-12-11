#ifndef ICONS_H
#define ICONS_H

#include <QColor>
#include <QIcon>

// 统一的矢量图标工厂：基于 res/icons/ 下的 Lucide SVG（ISC 协议），
// 由 QSvgRenderer 按主题色渲染，在高 DPI 和任意控件尺寸下保持清晰。
// 如需替换或新增图标，将同尺寸（24x24、currentColor）的 SVG 放入 res/icons 并注册到 resources.qrc 即可。
namespace Icons {

enum class Name {
    Play,
    Pause,
    Previous,
    Next,
    Volume,
    Muted,
    Fullscreen,
    ExitFullscreen,
    Pin,
    PinFilled,
    Mini,
    Lock,
    Unlock,
    Folder,
    Video,
    Add,
    More,
    Back,
    Close
};

QIcon icon(Name name, const QColor &color);
QIcon icon(Name name);  // 使用当前应用调色板的 ButtonText 颜色

} // namespace Icons

#endif // ICONS_H
