// Tests for Playlist (src/media/playlist.cpp): M3U parsing and TagLib metadata merging.
//
// Known bugs are recorded with QEXPECT_FAIL so the suite stays green while still
// documenting them. When a bug gets fixed, the check unexpectedly passes (XPASS),
// which Qt Test reports as a failure: delete the QEXPECT_FAIL line at that point.

#include "media/playlist.h"
#include "testutils.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

class TestPlaylist : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> tmp;

    QString path(const QString& name) const { return tmp->filePath(name); }

    // Write `contents` to a playlist file in this test's temp dir and parse it
    Playlist make_playlist(const QByteArray& contents, const QString& filename = u"test.m3u"_s)
    {
        const QString p = path(filename);
        if(!testutils::write_file(p, contents))
            qFatal("Could not write test playlist %s", qPrintable(p));
        return Playlist(p);
    }

    // Run the concurrent tagging step synchronously, the way PlaylistTagger
    // applies it on finish: results() blocks until every song has been tagged
    static void tag(Playlist& pl) { pl.set_songs(pl.tag_all_songs().results()); }

    static QStringList paths(const Playlist& pl)
    {
        QStringList res;
        for(const auto& song : pl.get_songs())
            res << song.path;
        return res;
    }

private slots:
    // Fresh directory per test so song files from one test can't affect another
    void init()
    {
        tmp = std::make_unique<QTemporaryDir>();
        QVERIFY(tmp->isValid());
    }

    void cleanup() { tmp.reset(); }

    // --- File-level behaviour ---------------------------------------------------

    void missing_file_is_empty()
    {
        Playlist pl(path(u"nope.m3u"_s));
        QVERIFY(pl.empty());
    }

    void empty_file_is_empty()
    {
        QVERIFY(make_playlist("").empty());
    }

    void header_only_is_empty()
    {
        QVERIFY(make_playlist("#EXTM3U\n").empty());
    }

    void name_is_file_name_without_extension()
    {
        QCOMPARE(make_playlist("a.mp3\n", u"Road Trip.m3u8"_s).get_name(), u"Road Trip"_s);
    }

    void name_keeps_inner_dots()
    {
        auto pl = make_playlist("a.mp3\n", u"mix.v2.m3u"_s);
        QEXPECT_FAIL("", "Review #9: QFileInfo::baseName() cuts at the first dot", Abort);
        QCOMPARE(pl.get_name(), u"mix.v2"_s);
    }

    // --- Plain (non-extended) M3U -----------------------------------------------

    void plain_m3u_lists_paths_in_order()
    {
        auto pl = make_playlist("one.mp3\nsub/two.flac\n/abs/three.ogg\n");
        QCOMPARE(paths(pl),
                 (QStringList{path(u"one.mp3"_s), path(u"sub/two.flac"_s), u"/abs/three.ogg"_s}));
        for(const auto& song : pl.get_songs())
        {
            QVERIFY(song.title.isEmpty());
            QCOMPARE(song.duration_sec, 0u);
        }
    }

    void plain_m3u_ignores_comments_and_extinf()
    {
        // Without the #EXTM3U header, every '#' line is a comment, including #EXTINF
        auto pl = make_playlist("# my playlist\n#EXTINF:10,A - B\none.mp3\n");
        QCOMPARE(paths(pl), QStringList{path(u"one.mp3"_s)});
        QVERIFY(pl.get_songs().first().title.isEmpty());
    }

    void missing_trailing_newline()
    {
        QCOMPARE(paths(make_playlist("one.mp3\ntwo.mp3")),
                 (QStringList{path(u"one.mp3"_s), path(u"two.mp3"_s)}));
    }

    void crlf_line_endings()
    {
        auto pl = make_playlist("#EXTM3U\r\n#EXTINF:10,Artist - Title\r\none.mp3\r\n");
        QCOMPARE(paths(pl), QStringList{path(u"one.mp3"_s)});
        QCOMPARE(pl.get_songs().first().title, u"Title"_s);
    }

    void blank_lines_are_skipped()
    {
        // Includes a whitespace-only line, which must be treated the same as an empty one
        auto pl = make_playlist("one.mp3\n\n   \t\ntwo.mp3\n\n");
        QCOMPARE(paths(pl), (QStringList{path(u"one.mp3"_s), path(u"two.mp3"_s)}));
    }

    void blank_line_between_extinf_and_path_keeps_metadata()
    {
        auto pl = make_playlist("#EXTM3U\n#EXTINF:10,Artist - Title\n\none.mp3\n");
        QCOMPARE(paths(pl), QStringList{path(u"one.mp3"_s)});
        QCOMPARE(pl.get_songs().first().title, u"Title"_s);
    }

    // --- Extended M3U (#EXTINF) ---------------------------------------------------

    void extinf_artist_and_title()
    {
        auto pl = make_playlist("#EXTM3U\n#EXTINF:215,Daft Punk - One More Time\none.mp3\n");
        QCOMPARE(pl.get_songs().size(), 1);
        const Song& s = pl.get_songs().first();
        QCOMPARE(s.artist, u"Daft Punk"_s);
        QCOMPARE(s.title, u"One More Time"_s);
        QCOMPARE(s.duration_sec, 215u);
        QCOMPARE(s.path, path(u"one.mp3"_s));
    }

    void extinf_title_only()
    {
        auto pl = make_playlist("#EXTM3U\n#EXTINF:60,Just A Title\none.mp3\n");
        const Song& s = pl.get_songs().first();
        QVERIFY(s.artist.isEmpty());
        QCOMPARE(s.title, u"Just A Title"_s);
    }

    void extinf_negative_duration_is_zero()
    {
        // -1 means "unknown length" in the extended M3U convention
        auto pl = make_playlist("#EXTM3U\n#EXTINF:-1,Stream Title\none.mp3\n");
        QCOMPARE(pl.get_songs().first().duration_sec, 0u);
        QCOMPARE(pl.get_songs().first().title, u"Stream Title"_s);
    }

    void extinf_without_comma_is_ignored()
    {
        auto pl = make_playlist("#EXTM3U\n#EXTINF:123\none.mp3\n");
        QCOMPARE(paths(pl), QStringList{path(u"one.mp3"_s)});
        QCOMPARE(pl.get_songs().first().duration_sec, 0u);
    }

    void extinf_applies_only_to_next_entry()
    {
        auto pl = make_playlist("#EXTM3U\n"
                                "#EXTINF:10,A - First\n"
                                "one.mp3\n"
                                "two.mp3\n");
        QCOMPARE(pl.get_songs().size(), 2);
        QCOMPARE(pl.get_songs().at(0).title, u"First"_s);
        QVERIFY(pl.get_songs().at(1).title.isEmpty());
        QCOMPARE(pl.get_songs().at(1).duration_sec, 0u);
    }

    void url_entries_are_skipped_without_leaking_metadata()
    {
        // Regression test for 96883c6: the EXTINF info for a skipped URL must not
        // end up on the next local file
        auto pl = make_playlist("#EXTM3U\n"
                                "#EXTINF:-1,Radio - Stream\n"
                                "https://example.com/stream\n"
                                "#EXTINF:5,Local - Song\n"
                                "http://example.com/a.mp3\n"
                                "rtsp://example.com/b\n"
                                "local.mp3\n");
        QCOMPARE(paths(pl), QStringList{path(u"local.mp3"_s)});
        QVERIFY(pl.get_songs().first().title.isEmpty());
    }

    void utf8_bom_before_header()
    {
        auto pl = make_playlist("\xEF\xBB\xBF#EXTM3U\n#EXTINF:10,Artist - Title\none.mp3\n");
        QCOMPARE(paths(pl), QStringList{path(u"one.mp3"_s)});
        QCOMPARE(pl.get_songs().first().title, u"Title"_s);
    }

    void utf8_text_and_paths()
    {
        auto pl = make_playlist("#EXTM3U\n#EXTINF:10,Björk - Jóga\nBjörk/Jóga.flac\n",
                                u"ünïcode.m3u8"_s);
        QCOMPARE(pl.get_name(), u"ünïcode"_s);
        const Song& s = pl.get_songs().first();
        QCOMPARE(s.artist, u"Björk"_s);
        QCOMPARE(s.title, u"Jóga"_s);
        QCOMPARE(s.path, path(u"Björk/Jóga.flac"_s));
    }

    void hyphenated_artist()
    {
        auto pl = make_playlist("#EXTM3U\n#EXTINF:10,Jay-Z - 99 Problems\none.mp3\n");
        const Song& s = pl.get_songs().first();
        QCOMPARE(s.artist, u"Jay-Z"_s);
        QCOMPARE(s.title, u"99 Problems"_s);
    }

    void unknown_directive_keeps_pending_extinf()
    {
        auto pl = make_playlist("#EXTM3U\n"
                                "#EXTINF:10,Artist - Title\n"
                                "#EXTALB:Some Album\n"
                                "one.mp3\n");
        QCOMPARE(paths(pl), QStringList{path(u"one.mp3"_s)});
        QCOMPARE(pl.get_songs().first().title, u"Title"_s);
        QCOMPARE(pl.get_songs().first().duration_sec, 10u);
    }

    // Not tested: "#EXTINF,x:y" (comma before colon). It currently hits a negative
    // QString::sliced() length (review #5), which asserts in debug builds and is UB in release.

    // --- Path normalization -------------------------------------------------------
    // Entries resolve against the playlist's directory while parsing, so they match the
    // absolute paths a directory scan produces even if the playlist is never tagged

    void dot_segments_are_removed()
    {
        // Expected values are spelled out already clean rather than built with
        // QDir::cleanPath, so the test doesn't reuse the logic it is checking
        QVERIFY(QDir(tmp->path()).mkpath(u"lists"_s));
        auto pl = make_playlist("./a.mp3\n../music/b.mp3\nsub/../c.mp3\n/abs/./x/../d.ogg\n",
                                u"lists/list.m3u"_s);
        QCOMPARE(paths(pl),
                 (QStringList{path(u"lists/a.mp3"_s),
                              path(u"music/b.mp3"_s),
                              path(u"lists/c.mp3"_s),
                              u"/abs/d.ogg"_s}));
    }

    void spellings_of_one_file_normalize_equal()
    {
        // Playlist membership is counted by comparing paths, so every way of
        // writing the same file must produce the identical string
        const QByteArray absolute = path(u"a.mp3"_s).toUtf8();
        auto pl = make_playlist("a.mp3\n./a.mp3\nsub/../a.mp3\n" + absolute + "\n");
        QCOMPARE(paths(pl), QStringList(4, path(u"a.mp3"_s)));
    }

    // --- Merging TagLib metadata (tag_all_songs) ----------------------------------

    void tags_override_m3u_metadata()
    {
        QVERIFY(testutils::write_silent_wav(path(u"song.wav"_s), 2));
        QVERIFY(testutils::write_tags(
            path(u"song.wav"_s),
            {.title = u"Tag Title"_s, .artist = u"Tag Artist"_s, .album = u"Tag Album"_s, .track = 3}));

        auto pl = make_playlist("#EXTM3U\n#EXTINF:999,M3U Artist - M3U Title\nsong.wav\n");
        tag(pl);
        const Song& s = pl.get_songs().first();
        QCOMPARE(s.title, u"Tag Title"_s);
        QCOMPARE(s.artist, u"Tag Artist"_s);
        QCOMPARE(s.album, u"Tag Album"_s);
        QCOMPARE(s.track, 3u);
        QCOMPARE(s.duration_sec, 2u);
    }

    void m3u_metadata_is_fallback_for_empty_tags()
    {
        QVERIFY(testutils::write_silent_wav(path(u"untagged.wav"_s), 2));

        auto pl = make_playlist("#EXTM3U\n#EXTINF:999,M3U Artist - M3U Title\nuntagged.wav\n");
        tag(pl);
        const Song& s = pl.get_songs().first();
        QCOMPARE(s.title, u"M3U Title"_s);
        QCOMPARE(s.artist, u"M3U Artist"_s);
        QCOMPARE(s.duration_sec, 2u); // the real length beats the playlist's claim
    }

    void missing_song_file_keeps_m3u_metadata()
    {
        auto pl = make_playlist("#EXTM3U\n#EXTINF:999,M3U Artist - M3U Title\nmissing.wav\n");
        tag(pl);
        const Song& s = pl.get_songs().first();
        QCOMPARE(s.title, u"M3U Title"_s);
        QCOMPARE(s.duration_sec, 999u);
    }

    void relative_paths_resolve_against_playlist_dir()
    {
        // The playlist lives in a subdirectory and the process cwd is elsewhere,
        // so this only passes if paths resolve relative to the playlist file
        QVERIFY(QDir(tmp->path()).mkpath(u"lists/music"_s));
        QVERIFY(testutils::write_silent_wav(path(u"lists/music/song.wav"_s), 1));
        QVERIFY(testutils::write_tags(path(u"lists/music/song.wav"_s), {.title = u"Found"_s}));

        auto pl = make_playlist("music/song.wav\n", u"lists/list.m3u"_s);
        tag(pl);
        QCOMPARE(pl.get_songs().first().title, u"Found"_s);
    }

    void absolute_paths_are_used_as_is()
    {
        QTemporaryDir other;
        QVERIFY(other.isValid());
        const QString song_path = other.filePath(u"elsewhere.wav"_s);
        QVERIFY(testutils::write_silent_wav(song_path, 1));
        QVERIFY(testutils::write_tags(song_path, {.title = u"Absolute"_s}));

        auto pl = make_playlist(song_path.toUtf8() + "\n");
        tag(pl);
        QCOMPARE(pl.get_songs().first().title, u"Absolute"_s);
    }

    // --- Tagging API contract (tag_all_songs / set_songs) -------------------------

    void constructor_only_parses()
    {
        // Tagging is a separate async step now; a fresh Playlist holds M3U data only,
        // but its paths must already be absolute so untagged playlists can be matched
        QVERIFY(testutils::write_silent_wav(path(u"song.wav"_s), 2));
        QVERIFY(testutils::write_tags(path(u"song.wav"_s), {.title = u"Tag Title"_s}));

        auto pl = make_playlist("#EXTM3U\n#EXTINF:999,M3U Artist - M3U Title\nsong.wav\n");
        QCOMPARE(pl.get_songs().first().title, u"M3U Title"_s);
        QCOMPARE(pl.get_songs().first().duration_sec, 999u);
        QCOMPARE(pl.get_songs().first().path, path(u"song.wav"_s));
    }

    void tag_all_songs_does_not_modify_playlist()
    {
        // Workers return values; the playlist only changes once set_songs() is called
        QVERIFY(testutils::write_silent_wav(path(u"song.wav"_s), 1));
        QVERIFY(testutils::write_tags(path(u"song.wav"_s), {.title = u"Tag Title"_s}));

        auto pl = make_playlist("#EXTM3U\n#EXTINF:5,A - M3U Title\nsong.wav\n");
        const QList<Song> results = pl.tag_all_songs().results();
        QCOMPARE(results.first().title, u"Tag Title"_s);
        QCOMPARE(pl.get_songs().first().title, u"M3U Title"_s);
    }

    void tag_all_songs_preserves_order()
    {
        // PlaylistTagger hands results() straight to set_songs(), so index i must stay song i
        // even though songs are tagged on different threads
        const int count = 16;
        QByteArray contents;
        for(int i = 0; i < count; i++)
        {
            const QString name = QString(u"song%1.wav"_s).arg(i);
            QVERIFY(testutils::write_silent_wav(path(name), 1));
            QVERIFY(testutils::write_tags(path(name), {.title = QString(u"Title %1"_s).arg(i)}));
            contents += name.toUtf8() + "\n";
        }

        auto pl = make_playlist(contents);
        tag(pl);
        QCOMPARE(pl.get_songs().size(), count);
        for(int i = 0; i < count; i++)
        {
            QCOMPARE(pl.get_songs().at(i).path, path(QString(u"song%1.wav"_s).arg(i)));
            QCOMPARE(pl.get_songs().at(i).title, QString(u"Title %1"_s).arg(i));
        }
    }

    void tag_all_songs_on_empty_playlist()
    {
        auto pl     = make_playlist("#EXTM3U\n");
        auto future = pl.tag_all_songs();
        future.waitForFinished();
        QVERIFY(future.isFinished());
        QVERIFY(future.results().isEmpty());
    }

    void set_songs_replaces_contents()
    {
        auto pl = make_playlist("one.mp3\ntwo.mp3\n");
        pl.set_songs({});
        QVERIFY(pl.empty());
    }
};

QTEST_MAIN(TestPlaylist)
#include "tst_playlist.moc"
