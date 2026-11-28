#ifndef PLAYLIST_H
#define PLAYLIST_H

#include "song.h"
#include <QFuture>
#include <QHash>
#include <QString>
#include <QVector>

class Playlist
{
public:
    explicit Playlist(const QString& filepath);
    bool                             empty() const;
    const QVector<Song>&             get_songs() const;
    const QHash<QString, qsizetype>& get_song_histogram();
    void                             set_songs(QVector<Song> other);
    QString                          get_name() const;
    QString                          get_path() const;
    QFuture<Song>                    tag_all_songs() const;
    size_t                           size() const;
    bool                             tagged() const;

private:
    inline static uint32_t    num_playlists = 0;
    QString                   fp;
    QString                   name;
    bool                      is_ext    = false;
    bool                      is_tagged = false;
    QVector<Song>             songs;
    QHash<QString, qsizetype> song_histogram;

    void        parse_m3u();
    static Song tag_song(Song s);
};

#endif /* PLAYLIST_H */
