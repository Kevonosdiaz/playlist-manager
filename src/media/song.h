#ifndef SONG_H
#define SONG_H

#include <QImage>
#include <QString>

struct Song
{
    QString   title, artist, album, path;
    QImage    cover;
    qsizetype num_copies   = 0;
    qsizetype track        = 0;
    qsizetype duration_sec = -1;
};

#endif /* SONG_H */
