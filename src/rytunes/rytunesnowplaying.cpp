/*
 * ryTunes, a fork of Strawberry Music Player
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include <QLabel>
#include <QPushButton>
#include <QButtonGroup>
#include <QStackedWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QMouseEvent>
#include <QShowEvent>
#include <QPainter>
#include <QPainterPath>
#include <QDir>
#include <QFileInfo>

#include "core/application.h"
#include "core/player.h"
#include "engine/enginebase.h"
#include "playlist/playlist.h"
#include "playlist/playlistitem.h"
#include "playlist/playlistmanager.h"
#include "covermanager/currentalbumcoverloader.h"
#include "lyrics/lyricsfetcher.h"

#include "rytunesnowplaying.h"
#include "rytuneslibrary.h"
#include "rytunesplayerbar.h"
#include "rytunestheme.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

constexpr int kCoverSize = 380;
constexpr int kUpNextCount = 25;
constexpr qint64 kNsecPerMsec = 1000000LL;

QString HomeRelative(const QString &path) {
  const QString home = QDir::homePath();
  return path.startsWith(home) ? u"~"_s + path.mid(home.length()) : path;
}

}  // namespace

NowPlayingPage::NowPlayingPage(BrowseHost *host, QWidget *parent)
    : BrowsePage(host, parent),
      colors_(Backdrop::WarmColors()),
      current_line_(-1),
      fetcher_(new LyricsFetcher(host->app()->lyrics_providers(), this)),
      fetch_id_(0) {

  QHBoxLayout *layout = new QHBoxLayout(this);
  layout->setContentsMargins(44, 4, 44, 24);
  layout->setSpacing(36);

  // Left (380): cover, title, artist · album, file details.
  QVBoxLayout *left = new QVBoxLayout;
  left->setSpacing(4);
  cover_ = new QLabel(this);
  cover_->setFixedSize(kCoverSize, kCoverSize);
  left->addWidget(cover_);
  left->addSpacing(16);
  title_ = Kit::Label(QString(), 32, QFont::ExtraBold, u"rtHeroTitle"_s, this);
  title_->setWordWrap(true);
  title_->setFixedWidth(kCoverSize);
  left->addWidget(title_);
  QHBoxLayout *links = new QHBoxLayout;
  links->setSpacing(6);
  artist_ = new QPushButton(this);
  artist_->setObjectName(u"rtWhiteLink"_s);
  artist_->setFont(Theme::Font(14, QFont::DemiBold));
  artist_->setCursor(Qt::PointingHandCursor);
  QObject::connect(artist_, &QPushButton::clicked, this, [this]() { if (song_.is_valid()) host_->ShowArtist(song_.effective_albumartist()); });
  album_ = new QPushButton(this);
  album_->setObjectName(u"rtGreyLink"_s);
  album_->setFont(Theme::Font(14));
  album_->setCursor(Qt::PointingHandCursor);
  QObject::connect(album_, &QPushButton::clicked, this, [this]() { if (song_.is_valid()) host_->ShowAlbum(Library::AlbumKey(song_)); });
  links->addWidget(artist_);
  links->addWidget(Kit::Label(u"·"_s, 14, QFont::Normal, u"rtSecondary"_s, this));
  links->addWidget(album_);
  links->addStretch();
  left->addLayout(links);
  left->addSpacing(18);
  details_ = new QGridLayout;
  details_->setHorizontalSpacing(20);
  details_->setVerticalSpacing(8);
  left->addLayout(details_);
  left->addStretch();
  layout->addLayout(left);

  // Right: pills and the tabs.
  QVBoxLayout *right = new QVBoxLayout;
  right->setSpacing(18);
  QHBoxLayout *pills = new QHBoxLayout;
  pills->setSpacing(8);
  QButtonGroup *group = new QButtonGroup(this);
  const QStringList names{tr("Lyrics"), tr("Up next"), tr("Album"), tr("Artist info")};
  for (int i = 0; i < names.count(); ++i) {
    QPushButton *pill = Kit::Pill(names[i], this);
    pill->setObjectName(u"rtFilterPill"_s);
    pill->setCheckable(true);
    group->addButton(pill);
    QObject::connect(pill, &QPushButton::clicked, this, [this, i]() { ShowTab(static_cast<Tab>(i)); });
    pills->addWidget(pill);
    tabs_ << pill;
  }
  pills->addStretch();
  right->addLayout(pills);
  stack_ = new QStackedWidget(this);

  // Lyrics: one label per line, 30/700.
  QWidget *lyrics_content = new QWidget;
  lyrics_content->setObjectName(u"rtBrowsePage"_s);
  lyrics_layout_ = new QVBoxLayout(lyrics_content);
  lyrics_layout_->setContentsMargins(0, 0, 0, 0);
  lyrics_layout_->setSpacing(4);
  lyrics_footnote_ = Kit::Label(QString(), 11, QFont::Normal, u"rtTertiary"_s, lyrics_content);
  lyrics_footnote_->setTextFormat(Qt::RichText);
  lyrics_footnote_->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
  QObject::connect(lyrics_footnote_, &QLabel::linkActivated, this, [this]() { if (song_.is_valid()) host_->EditTags(SongList() << song_); });
  lyrics_layout_->addSpacing(18);
  lyrics_layout_->addWidget(lyrics_footnote_);
  lyrics_layout_->addStretch();
  lyrics_area_ = new QScrollArea(stack_);
  lyrics_area_->setObjectName(u"rtPageScroll"_s);
  lyrics_area_->setWidgetResizable(true);
  lyrics_area_->setFrameShape(QFrame::NoFrame);
  lyrics_area_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  lyrics_area_->setWidget(lyrics_content);
  stack_->addWidget(lyrics_area_);

  // Up next: the songs after the current one in the playing playlist.
  QWidget *up_next_page = new QWidget(stack_);
  QVBoxLayout *up_next_layout = new QVBoxLayout(up_next_page);
  up_next_layout->setContentsMargins(0, 0, 0, 0);
  up_next_ = new TrackTable(host_, {TrackTableModel::Column::Number, TrackTableModel::Column::Title, TrackTableModel::Column::Artist, TrackTableModel::Column::Time}, up_next_page);
  up_next_->track_model()->SetNumberByPosition(true);
  up_next_->track_model()->SetShowThumbnails(true);
  up_next_->header()->hide();
  QObject::connect(up_next_, &TrackTable::SongActivated, this, [this](const int row) {
    Playlist *playlist = host_->app()->playlist_manager()->active();
    if (playlist && playlist->current_row() >= 0) host_->app()->player()->PlayAt(playlist->current_row() + 1 + row, false, 0, EngineBase::TrackChangeType::Manual, Playlist::AutoScroll::Maybe, true, true);
  });
  up_next_layout->addWidget(up_next_);
  stack_->addWidget(up_next_page);

  // Album: its tracks.
  QWidget *album_page = new QWidget(stack_);
  QVBoxLayout *album_layout = new QVBoxLayout(album_page);
  album_layout->setContentsMargins(0, 0, 0, 0);
  album_layout->setSpacing(10);
  album_title_ = Kit::Label(QString(), 18, QFont::Bold, u"rtSectionTitle"_s, album_page);
  album_layout->addWidget(album_title_);
  album_tracks_ = new TrackTable(host_, {TrackTableModel::Column::Number, TrackTableModel::Column::Title, TrackTableModel::Column::Heart, TrackTableModel::Column::Time}, album_page);
  album_tracks_->header()->hide();
  QObject::connect(album_tracks_, &TrackTable::SongActivated, this, [this](const int row) { host_->PlaySongs(album_tracks_->track_model()->songs(), row, false); });
  album_layout->addWidget(album_tracks_, 1);
  stack_->addWidget(album_page);

  // Artist info: the artist's albums in the collection.
  QWidget *artist_page = new QWidget(stack_);
  QVBoxLayout *artist_layout = new QVBoxLayout(artist_page);
  artist_layout->setContentsMargins(0, 0, 0, 0);
  artist_layout->setSpacing(10);
  QHBoxLayout *artist_header = new QHBoxLayout;
  artist_title_ = Kit::Label(QString(), 18, QFont::Bold, u"rtSectionTitle"_s, artist_page);
  QPushButton *open_artist = Kit::Pill(tr("Artist page"), artist_page);
  QObject::connect(open_artist, &QPushButton::clicked, this, [this]() { if (song_.is_valid()) host_->ShowArtist(song_.effective_albumartist()); });
  artist_header->addWidget(artist_title_);
  artist_header->addStretch();
  artist_header->addWidget(open_artist);
  artist_layout->addLayout(artist_header);
  artist_albums_ = new AlbumGrid(host_, artist_page);
  artist_layout->addWidget(artist_albums_, 1);
  stack_->addWidget(artist_page);

  right->addWidget(stack_, 1);
  layout->addLayout(right, 1);

  line_timer_.setInterval(200);
  QObject::connect(&line_timer_, &QTimer::timeout, this, &NowPlayingPage::UpdateLyricsLine);
  QObject::connect(fetcher_, &LyricsFetcher::LyricsFetched, this, &NowPlayingPage::LyricsFetched);
  PlaylistManager *playlist_manager = &*host_->app()->playlist_manager();
  QObject::connect(playlist_manager, &PlaylistManager::CurrentSongChanged, this, &NowPlayingPage::SongChanged);
  QObject::connect(playlist_manager, &PlaylistManager::PlaylistChanged, this, &NowPlayingPage::UpdateUpNext);
  QObject::connect(playlist_manager, &PlaylistManager::ActiveChanged, this, &NowPlayingPage::UpdateUpNext);
  QObject::connect(&*host_->app()->current_albumcover_loader(), &CurrentAlbumCoverLoader::AlbumCoverLoaded, this, &NowPlayingPage::CoverLoaded);
  QObject::connect(&*host_->app()->player(), &Player::Stopped, this, [this]() { SongChanged(Song()); });
  QObject::connect(library_, &Library::Changed, this, &NowPlayingPage::UpdateAlbumTab);

  ShowTab(Tab::Lyrics);
  SongChanged(playlist_manager->active() ? playlist_manager->active()->current_item_metadata() : Song());

}

void NowPlayingPage::ShowTab(const Tab tab) {
  const int index = static_cast<int>(tab);
  tabs_.value(index)->setChecked(true);
  stack_->setCurrentIndex(index);
}

void NowPlayingPage::showEvent(QShowEvent *e) {
  BrowsePage::showEvent(e);
  UpdateLyricsLine();
}

void NowPlayingPage::SongChanged(const Song &song) {

  song_ = song;
  if (!song.is_valid()) {
    cover_->setPixmap(Library::Placeholder(QString(), kCoverSize));
    title_->setText(tr("Nothing playing"));
    artist_->setText(QString());
    album_->setText(QString());
    UpdateDetails();
    ClearLyrics(tr("Play a song to see its lyrics."));
    UpdateUpNext();
    UpdateAlbumTab();
    return;
  }

  title_->setText(song.PrettyTitle());
  artist_->setText(QString(song.artist().isEmpty() ? song.effective_albumartist() : song.artist()).replace(u'&', u"&&"_s));
  album_->setText(QString(song.album()).replace(u'&', u"&&"_s));
  UpdateDetails();
  UpdateUpNext();
  UpdateAlbumTab();

  // Lyrics from the tags first, then the lyrics providers.
  if (!song.synced_lyrics().isEmpty() || !song.lyrics().isEmpty()) {
    SetLyrics(song.lyrics(), song.synced_lyrics(), tr("Lyrics from the file's tags"));
  }
  else if (!song.artist().isEmpty() && !song.title().isEmpty()) {
    ClearLyrics(tr("Looking for lyrics…"));
    fetcher_->Clear();
    fetch_id_ = fetcher_->Search(song.effective_albumartist(), song.artist(), song.album(), song.title(), song.length_nanosec() / 1000000000LL, true);
  }
  else {
    ClearLyrics(tr("No lyrics found."));
  }

}

void NowPlayingPage::CoverLoaded(const Song &song, const AlbumCoverLoaderResult &result) {

  Q_UNUSED(song)
  const QImage image = result.success ? result.album_cover.image : QImage();
  colors_ = Backdrop::ColorsFromImage(image);
  Q_EMIT BackdropColorsChanged();
  QPixmap pixmap = image.isNull() ? Library::Placeholder(song_.album(), kCoverSize) : QPixmap::fromImage(image.scaled(kCoverSize, kCoverSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
  QPixmap rounded(kCoverSize, kCoverSize);
  rounded.fill(Qt::transparent);
  QPainter painter(&rounded);
  painter.setRenderHint(QPainter::Antialiasing);
  QPainterPath path;
  path.addRoundedRect(QRectF(0, 0, kCoverSize, kCoverSize), 6, 6);
  painter.setClipPath(path);
  painter.drawPixmap(0, 0, pixmap);
  painter.end();
  cover_->setPixmap(rounded);

}

void NowPlayingPage::UpdateDetails() {

  while (QLayoutItem *item = details_->takeAt(0)) {
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }
  if (!song_.is_valid()) return;

  QList<QPair<QString, QString>> rows;
  QString format = PlayerBar::QualityText(song_).section(u" · "_s, 0, 0);
  if (song_.filetype() != Song::FileType::Unknown) format += u" · "_s + song_.TextForFiletype();
  rows << qMakePair(tr("Format"), format);
  if (song_.samplerate() > 0) rows << qMakePair(tr("Sample rate"), QString::number(song_.samplerate() / 1000.0, 'f', song_.samplerate() % 1000 == 0 ? 0 : 1) + u" kHz"_s);
  if (song_.bitdepth() > 0) rows << qMakePair(tr("Bit depth"), tr("%1 bit").arg(song_.bitdepth()));
  if (song_.bitrate() > 0) rows << qMakePair(tr("Bitrate"), tr("%1 kbps").arg(song_.bitrate()));
  if (song_.track() > 0) {
    const Album *album = library_->album(Library::AlbumKey(song_));
    rows << qMakePair(tr("Track"), album ? tr("%1 of %2").arg(song_.track()).arg(album->songs.count()) : QString::number(song_.track()));
  }
  if (song_.url().isLocalFile()) rows << qMakePair(tr("File"), HomeRelative(QDir::toNativeSeparators(song_.url().toLocalFile())));
  else rows << qMakePair(tr("Location"), song_.url().toString());

  for (int i = 0; i < rows.count(); ++i) {
    QLabel *name = Kit::Label(rows[i].first, 12, QFont::Normal, u"rtTertiary"_s, this);
    QLabel *value = Kit::Label(QString(), 12, QFont::Normal, u"rtSecondary"_s, this);
    value->setText(QFontMetrics(value->font()).elidedText(rows[i].second, Qt::ElideMiddle, kCoverSize - 110));
    value->setToolTip(rows[i].second);
    details_->addWidget(name, i, 0);
    details_->addWidget(value, i, 1);
  }
  details_->setColumnStretch(1, 1);

}

void NowPlayingPage::LyricsFetched(const quint64 id, const LyricsSearchResult &result) {

  if (id != fetch_id_) return;
  if (result.lyrics.isEmpty() && result.synced_lyrics.isEmpty()) {
    ClearLyrics(tr("No lyrics found."));
    return;
  }
  SetLyrics(result.lyrics, result.synced_lyrics, tr("Lyrics from %1").arg(result.provider));

}

void NowPlayingPage::ClearLyrics(const QString &message) {
  SetLyrics(message, QString(), QString());
}

void NowPlayingPage::SetLyrics(const QString &lyrics, const QString &synced_lyrics, const QString &source) {

  for (QLabel *label : std::as_const(lyrics_labels_)) label->deleteLater();
  lyrics_labels_.clear();
  synced_lines_.clear();
  current_line_ = -1;
  line_timer_.stop();

  QStringList lines;
  if (!synced_lyrics.isEmpty()) {
    if (const std::optional<Utilities::LRCLines> parsed = Utilities::ParseLRC(synced_lyrics); parsed && !parsed->isEmpty()) {
      synced_lines_ = *parsed;
      for (const Utilities::LRCLine &line : std::as_const(synced_lines_)) lines << line.text;
    }
  }
  if (synced_lines_.isEmpty()) lines = lyrics.split(u'\n');
  while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) lines.removeLast();

  const bool synced = !synced_lines_.isEmpty();
  const bool message = source.isEmpty();
  for (int i = 0; i < lines.count(); ++i) {
    QLabel *label = new QLabel(lines[i].isEmpty() ? u" "_s : lines[i]);
    label->setObjectName(u"rtLyricLine"_s);
    label->setWordWrap(true);
    label->setFont(Theme::Font(message ? 16 : (synced ? 30 : 24), message ? QFont::Normal : QFont::Bold));
    label->setProperty("state", message ? u"message"_s : (synced ? u"inactive"_s : u"plain"_s));
    if (synced) {
      label->setCursor(Qt::PointingHandCursor);
      label->setProperty("line", i);
      label->installEventFilter(this);
    }
    lyrics_layout_->insertWidget(lyrics_labels_.count(), label);
    lyrics_labels_ << label;
  }

  lyrics_footnote_->setVisible(!source.isEmpty());
  lyrics_footnote_->setText(source.isEmpty() ? QString() : source.toHtmlEscaped() + u" · <a href=\"edit\" style=\"color:#8A8A92;\">"_s + tr("Edit lyrics") + u"</a>"_s);
  lyrics_area_->verticalScrollBar()->setValue(0);
  if (synced) {
    line_timer_.start();
    UpdateLyricsLine();
  }

}

void NowPlayingPage::UpdateLyricsLine() {

  if (synced_lines_.isEmpty() || !isVisible()) return;
  const qint64 position_msec = host_->app()->player()->engine()->position_nanosec() / kNsecPerMsec;
  int line = -1;
  for (int i = 0; i < synced_lines_.count(); ++i) {
    if (static_cast<qint64>(synced_lines_[i].time) <= position_msec) line = i;
    else break;
  }
  if (line == current_line_) return;

  auto set_state = [this](const int index, const QString &state) {
    if (QLabel *label = lyrics_labels_.value(index)) {
      label->setProperty("state", state);
      label->style()->unpolish(label);
      label->style()->polish(label);
    }
  };
  set_state(current_line_, u"inactive"_s);
  current_line_ = line;
  set_state(current_line_, u"current"_s);

  // Keeps the current line about a third of the way down.
  if (QLabel *label = lyrics_labels_.value(current_line_)) {
    const int target = label->y() - lyrics_area_->viewport()->height() / 3;
    lyrics_area_->verticalScrollBar()->setValue(qMax(0, target));
  }

}

bool NowPlayingPage::eventFilter(QObject *object, QEvent *event) {

  // A click on a synced line seeks there.
  if (event->type() == QEvent::MouseButtonRelease) {
    if (QLabel *label = qobject_cast<QLabel*>(object)) {
      const int line = label->property("line").toInt();
      if (line >= 0 && line < synced_lines_.count()) {
        host_->app()->player()->SeekToNanosec(static_cast<quint64>(synced_lines_[line].time) * kNsecPerMsec);
        return true;
      }
    }
  }
  return BrowsePage::eventFilter(object, event);

}

void NowPlayingPage::UpdateUpNext() {

  SongList songs;
  Playlist *playlist = host_->app()->playlist_manager()->active();
  if (playlist && playlist->current_row() >= 0) {
    for (int row = playlist->current_row() + 1; row < playlist->rowCount() && songs.count() < kUpNextCount; ++row) {
      songs << playlist->item_at(row)->EffectiveMetadata();
    }
  }
  up_next_->SetSongs(songs);

}

void NowPlayingPage::UpdateAlbumTab() {

  const Album *album = song_.is_valid() ? library_->album(Library::AlbumKey(song_)) : nullptr;
  album_title_->setText(album ? album->title : (song_.is_valid() ? song_.album() : QString()));
  album_tracks_->SetSongs(album ? album->songs : SongList());
  const QString artist = song_.is_valid() ? song_.effective_albumartist() : QString();
  artist_title_->setText(artist);
  QStringList keys;
  if (const Artist *a = library_->artist(artist)) keys = a->album_keys;
  artist_albums_->SetAlbums(keys);

}

}  // namespace RyTunes
