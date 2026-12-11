#ifndef SONGTABLEMODEL_H
#define SONGTABLEMODEL_H

#include "playlist.h"
#include "song.h"
#include <QAbstractTableModel>
#include <QList>
#include <QPixmap>
#include <QString>

// Custom model for specific sorting features in song viewer
class SongTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    // NOTE: Columns is a sentinel value
    enum Column
    {
        AlbumArt = 0,
        Title,
        Artist,
        Album,
        Length,
        Track,
        NumCopies,
        Columns
    };

    explicit SongTableModel(QObject* parent = nullptr);

    int         rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int         columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant    data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant    headerData(int             section,
                           Qt::Orientation orientation,
                           int             role = Qt::DisplayRole) const override;
    void        sort(int column, Qt::SortOrder order) override;
    Song&       operator[](int row);
    const Song& at(int row) const;
    void        set_songs(QList<Song> other_songs);
    void        add_songs(QList<Song> other_songs);
    void        set_num_copies_in_playlist(const Playlist& pl);

private:
    QList<Song> songs;
};

#endif /* SONGTABLEMODEL_H */
