#include "playlist.h"
#include "tag.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFuture>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QtConcurrentMap>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

constexpr qsizetype MAX_SAMPLE_LINES = 50;

Playlist::Playlist(const QString& filepath)
    : fp(filepath)
{
    num_playlists++;
    QFileInfo fi(filepath);
    name = fi.baseName();
    parse_m3u();
}

bool Playlist::empty() const
{
    return songs.empty();
}

const QList<Song>& Playlist::get_songs() const
{
    return songs;
}

const QHash<QString, qsizetype>& Playlist::get_song_histogram() const
{
    // Reuse previously computed histogram
    if(!song_histogram.isEmpty())
        return song_histogram;

    song_histogram.reserve(songs.size());
    for(const auto& song : std::as_const(songs))
        ++song_histogram[song.path];

    return song_histogram;
}

void Playlist::set_songs(QList<Song> other)
{
    songs = std::move(other);
    // NOTE: set_songs() is used w/ tagged copy, so we can set is_tagged here
    is_tagged = true;
    song_histogram.clear();
}

// Handling file addition/removal -> exceptions?
// TODO:
void Playlist::add_song(Song& song)
{
    auto histogram = get_song_histogram();
    // Add to Playlist object (if new)
    if(!histogram.contains(song.path))
    {
        songs.append(song);
    }
    // Write change to Playlist's M3U file
    append_song_to_file(song);

    // Update song histogram
    histogram[song.path]++;
}

void Playlist::remove_song(Song& song)
{
    auto histogram = get_song_histogram();
    // Remove from Playlist object (if last copy)
    if(histogram.contains(song.path) && histogram.value(song.path) == 1)
    {
        // Write change to Playlist's M3U file
    }
    // Update song histogram
}

QString Playlist::get_name() const
{
    return name;
}

QString Playlist::get_path() const
{
    return fp;
}

// Override data in Playlist.songs concurrently with TagLib provided metadata
// Hooks up to a QFutureWatcher on GUI side in mainwindow to replace playlist songs
QFuture<Song> Playlist::tag_all_songs() const
{
    return QtConcurrent::mapped(songs, [](const Song& s) { return tag_song(s); });
}

size_t Playlist::size() const
{
    return static_cast<size_t>(songs.size());
}

bool Playlist::tagged() const
{
    return is_tagged;
}

// Sample file and determine playlist properties (e.g. EXTM3U, relative/abs path) from part of playlist
// Currently ignores EXTM3U directives besides #EXTM3U itself and #EXTINF
void Playlist::sample_m3u_style(const QStringList lines)
{
    if(lines.at(0).startsWith(u"#EXTM3U"_s))
    {
        is_ext = true;
    }

    // Sample up to first MAX_SAMPLE_LINES to determine path and entry style in file
    // We may want to also sample N last lines to see most recent style used
    qsizetype N       = std::min(MAX_SAMPLE_LINES, lines.size());
    int       num_abs = 0;

    const QDir base_dir(QFileInfo(fp).absolutePath());
    for(qsizetype i = 0; i < N; ++i)
    {
        const auto line = lines.at(i);
        if(line.startsWith(u"#"_s) && !is_ext)
        {
            continue;
        }
        else if(line.startsWith(u"#EXTINF"_s))
        {
            continue;
        }
        else if(line.startsWith(u"#"_s))
        {
            continue;
        }
        else if(line.startsWith(u"http://"_s) || line.startsWith(u"https://"_s)
                || line.startsWith(u"rtsp://"_s))
        {
            continue;
        }
        else
        {
            // Treat entire trimmed line as file path
            const auto l = line.trimmed();
            if(l.isEmpty())
                continue;

            QFileInfo song_info(base_dir, l);
            if(song_info.isAbsolute())
                ++num_abs;
        }
    }

    // Make judgement on what convention to follow based on results
    double prop_abs = num_abs / static_cast<double>(N);
    if(prop_abs >= 0.5)
        use_abs = true;
}

// TODO: Add missing logging
// TODO: Account for Byte Order Mark (BOM) at beginning & non UTF-8 encoding
void Playlist::parse_m3u()
{
    QFile       f(fp);
    QStringList lines;
    const QDir  base_dir(QFileInfo(fp).absolutePath());
    is_ext = false;
    if(f.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        // Currently use UTF-8 encoding only
        // expected for .m3u8 but also most newer files
        QTextStream in(&f);
        in.setEncoding(encoding);

        // One pass just to load into a list/vector for easier parsing later
        while(!in.atEnd())
            lines.append(in.readLine());

        if(lines.isEmpty())
        {
            // Log out info/error to user
            return;
        }

        // Determine style/convention to respect when modifying this playlist
        sample_m3u_style(lines);

        Song s;

        for(const auto& line : std::as_const(lines))
        {
            // #EXTINF:123,Artist Name – Track Title\n
            // artist - title.mp3
            if(line.startsWith(u"#"_s) && !is_ext)
            {
                // Log out info that # was found without beginning extension
                continue;
            }
            else if(line.startsWith(u"#EXTINF"_s))
            {
                // Capture number between ':' and ',' + text after ','
                auto colon_pos = line.indexOf(':');
                auto comma_pos = line.indexOf(',');
                // Ignore malformed EXTINF line
                if(colon_pos == -1 || comma_pos == -1)
                {
                    continue;
                }
                s.duration_sec = line.sliced(colon_pos + 1, comma_pos - colon_pos - 1).toUInt();
                // NOTE: remainder may contain extraneous information for other properties besides artist and title
                QString remainder = line.sliced(comma_pos + 1);

                // Attempt to split by Artist - Title, otherwise just Title
                const auto hyphen_pos = remainder.indexOf(" - ");
                if(hyphen_pos != -1)
                {
                    s.artist = remainder.sliced(0, hyphen_pos).trimmed();
                    s.title  = remainder.sliced(hyphen_pos + 3).trimmed();
                }
                else
                {
                    s.title = remainder;
                }
            }
            else if(line.startsWith(u"#"_s))
            {
                // Log unsupported directive, or comment
                continue;
            }
            else if(line.startsWith(u"http://"_s) || line.startsWith(u"https://"_s)
                    || line.startsWith(u"rtsp://"_s))
            {
                // Log unsupported URI type
                s = {};
                continue;
            }
            else
            {
                // Treat entire line as file path, add current song info to songs
                const auto l = line.trimmed();
                if(l.isEmpty())
                    continue;

                // Normalize to absolute path immediately
                QFileInfo song_info(base_dir, l);
                s.path = song_info.absoluteFilePath();
                songs.push_back(s);
                s = {};
            }
        }
    }
    else
    {
        // Log out error to user
    }
}

// Retag an individual song, to be called concurrently when tagging all songs
Song Playlist::tag_song(Song s)
{
    auto res = path_to_song(s.path);

    // Could log/keep count of failed tag attempts
    if(!res)
        return s;

    // Use TagLib metadata with existing M3U metadata as fallback
    if(!res->title.isEmpty())
        s.title = res->title;
    if(!res->artist.isEmpty())
        s.artist = res->artist;
    if(res->duration_sec)
        s.duration_sec = res->duration_sec;
    s.cover = res->cover;
    s.album = res->album;
    s.track = res->track;

    return s;
}

// Return entry to write to M3U file, including #EXTINF data if EXTM3U
QString Playlist::song_to_entry(Song& song)
{
    if(!is_ext)
        return song.path;

    // If EXTM3U, return EXTINF entry line + path line
    // #EXTINF:<dur>,<Artist - Title>
    if(!song.artist.isEmpty() && !song.title.isEmpty())
        return u"#EXTINF:%1,%2 - %3\n%4\n"_s.arg(song.duration_sec)
            .arg(song.artist)
            .arg(song.title)
            .arg(song.path);

    QString display_name = (!song.title.isEmpty()) ? song.title : song.path;
    return u"#EXTINF:%1,%2\n%3\n"_s.arg(song.duration_sec).arg(display_name).arg(song.path);
}

// TODO: Write to QSaveFile instead?
bool Playlist::append_song_to_file(Song& song)
{
    QFile f(fp);

    if(!f.open(QIODevice::Append | QIODevice::WriteOnly | QIODevice::Text))
    {
        // Log out error adding song
        return false;
    }

    // Append using existing style sampled from playlist
    QString     entry = song_to_entry(song);
    QTextStream out(&f);
    out.setEncoding(encoding);
    out << entry;
    return true;
}

// TODO:
bool Playlist::delete_song_from_file(Song& song)
{
    // Rewrite all lines except one instance of target song to QSaveFile
    Q_UNUSED(song);
    return true;
}
