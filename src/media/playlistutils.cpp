#include "playlistutils.h"

void set_num_copies(const Playlist& pl, QList<Song>& songs)
{
    const auto& pl_histogram = pl.get_song_histogram();
    // Use (absolute) path for checking duplicates/membership in playlist
    for(auto& song : songs)
    {
        if(pl_histogram.contains(song.path))
            song.num_copies = pl_histogram.value(song.path);
    }
}
