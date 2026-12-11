#ifndef PLAYLISTITEMDELEGATE_H
#define PLAYLISTITEMDELEGATE_H

#include <QStyledItemDelegate>

// 播放列表双行卡片代理：
// 第一行显示名称，第二行显示大小/时长/续播信息，
// 当前播放项带左侧蓝色竖条，有续播记录时底部显示细进度条。
class PlaylistItemDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit PlaylistItemDelegate(QObject *parent = nullptr);

    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
};

#endif // PLAYLISTITEMDELEGATE_H
