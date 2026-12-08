#ifndef PLAYLISTUTILS_H
#define PLAYLISTUTILS_H

#include "playlist.h"
#include "song.h"

#include <QList>

// Modify num_copies field on songs in-place
void set_num_copies(const Playlist& pl, QList<Song>& songs);

#endif /* PLAYLISTUTILS_H */
