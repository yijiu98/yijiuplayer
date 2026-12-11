#ifndef PLAYLISTDOCUMENT_H
#define PLAYLISTDOCUMENT_H

#include <QJsonArray>
#include <QString>

struct PlaylistDocument
{
    QString name;
    QJsonArray items;
};

#endif // PLAYLISTDOCUMENT_H
