#include "playlistitemdelegate.h"
#include "core/playlistmodel.h"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>

PlaylistItemDelegate::PlaylistItemDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

QSize PlaylistItemDelegate::sizeHint(const QStyleOptionViewItem &option,
                                     const QModelIndex &) const
{
    return QSize(qMax(200, option.rect.width()), 46);
}

void PlaylistItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                                 const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QPalette pal = option.palette;
    const bool isCurrent = index.data(PlaylistModel::CurrentRole).toBool();
    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;

    const QRect rowRect = option.rect;
    const QRect cardRect = rowRect.adjusted(4, 2, -4, -2);

    if (isCurrent) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(59, 130, 246, 28));
        painter->drawRoundedRect(cardRect, 6, 6);
        painter->setBrush(QColor(59, 130, 246));
        painter->drawRoundedRect(QRectF(cardRect.left(), cardRect.top() + 7,
                                        3.0, cardRect.height() - 14), 1.5, 1.5);
    } else if (selected) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(59, 130, 246, 48));
        painter->drawRoundedRect(cardRect, 6, 6);
    } else if (hovered) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(pal.color(QPalette::Button));
        painter->drawRoundedRect(cardRect, 6, 6);
    }

    const int leftPadding = isCurrent ? 14 : 10;
    const QRect iconRect(cardRect.left() + leftPadding, cardRect.top() + 12, 20, 20);
    const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
    if (!icon.isNull())
        icon.paint(painter, iconRect, Qt::AlignCenter, QIcon::Normal);

    const int textLeft = iconRect.right() + 9;
    const int textRight = cardRect.right() - 8;
    const int textWidth = qMax(0, textRight - textLeft);

    QFont titleFont = option.font;
    titleFont.setBold(isCurrent);
    const QFontMetrics titleMetrics(titleFont);
    const QString title = titleMetrics.elidedText(
        index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textWidth);

    QFont subFont = option.font;
    subFont.setPointSizeF(qMax(8.0, option.font.pointSizeF() - 1.2));
    const QFontMetrics subMetrics(subFont);
    const QString subtitle = subMetrics.elidedText(
        index.data(PlaylistModel::SubtitleRole).toString(), Qt::ElideRight, textWidth);

    const bool hasSubtitle = !subtitle.isEmpty();
    const int titleY = hasSubtitle ? cardRect.top() + 17 : cardRect.center().y() + 5;

    painter->setFont(titleFont);
    painter->setPen(isCurrent ? pal.color(QPalette::Highlight)
                              : pal.color(QPalette::Text));
    painter->drawText(QPoint(textLeft, titleY), title);

    if (hasSubtitle) {
        painter->setFont(subFont);
        painter->setPen(pal.color(QPalette::PlaceholderText));
        painter->drawText(QPoint(textLeft, cardRect.top() + 33), subtitle);
    }

    const int progress = index.data(PlaylistModel::ProgressRole).toInt();
    if (progress > 0) {
        const qreal barY = cardRect.bottom() - 1.5;
        const qreal barWidth = textWidth * qBound(0, progress, 100) / 100.0;
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(59, 130, 246, 45));
        painter->drawRoundedRect(QRectF(textLeft, barY, textWidth, 2.0), 1.0, 1.0);
        painter->setBrush(QColor(59, 130, 246));
        painter->drawRoundedRect(QRectF(textLeft, barY, barWidth, 2.0), 1.0, 1.0);
    }

    painter->restore();
}
