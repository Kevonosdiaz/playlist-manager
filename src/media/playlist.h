#ifndef PLAYLIST_H
#define PLAYLIST_H

#include "song.h"
#include <QFuture>
#include <QHash>
#include <QList>
#include <QString>

class Playlist
{
public:
    explicit Playlist(const QString& filepath);
    bool                             empty() const;
    const QList<Song>&               get_songs() const;
    const QHash<QString, qsizetype>& get_song_histogram() const;
    void                             set_songs(QList<Song> other);
    void                             add_song(Song& song);
    void                             remove_song(Song& song);
    QString                          get_name() const;
    QString                          get_path() const;
    QFuture<Song>                    tag_all_songs() const;
    size_t                           size() const;
    bool                             tagged() const;

private:
    inline static uint32_t            num_playlists = 0;
    QString                           fp;
    QString                           name;
    bool                              is_ext    = false;
    bool                              is_tagged = false;
    QList<Song>                       songs;
    mutable QHash<QString, qsizetype> song_histogram;

    void        parse_m3u();
    static Song tag_song(Song s);
};

#endif /* PLAYLIST_H */
