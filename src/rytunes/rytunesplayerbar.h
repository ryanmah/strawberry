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

#ifndef RYTUNESPLAYERBAR_H
#define RYTUNESPLAYERBAR_H

#include <QFrame>
#include <QImage>
#include <QString>

#include "core/song.h"
#include "playlist/playlistsequence.h"

class QAction;
class QLabel;
class QMenu;
class QSlider;
class QToolButton;
class Application;
class TrackSlider;
class AlbumCoverLoaderResult;

namespace RyTunes {

// The full-width player bar of the ryTunes main window: cover, title, artist, quality badge and heart on the left,
// the transport and the seek slider in the middle, lyrics, queue, output device, more and volume on the right.
// It uses MainWindow's actions and the existing TrackSlider, so the behavior is the same as the classic controls.
class PlayerBar : public QFrame {
  Q_OBJECT

 public:
  struct Actions {
    QAction *play_pause = nullptr;
    QAction *previous = nullptr;
    QAction *next = nullptr;
    QAction *stop = nullptr;
    QAction *stop_after = nullptr;
    QAction *love = nullptr;
    QAction *mute = nullptr;
    QAction *equalizer = nullptr;
    QAction *toggle_scrobbling = nullptr;
  };

  explicit PlayerBar(Application *app, const Actions &actions, TrackSlider *track_slider, PlaylistSequence *sequence, QWidget *analyzer, QWidget *parent = nullptr);

  static constexpr int kHeight = 88;

  // "MP3 · 44.1 kHz", or "FLAC · 96 kHz / 24-bit" for lossless files with a bit depth.
  static QString QualityText(const Song &song);

 public Q_SLOTS:
  void SongChanged(const Song &song);
  void AlbumCoverLoaded(const Song &song, const AlbumCoverLoaderResult &result);
  void Playing();
  void Paused();
  void Stopped();
  void VolumeChanged(const uint volume);
  void MuteChanged(const bool mute);
  void ShuffleModeChanged(const PlaylistSequence::ShuffleMode mode);
  void RepeatModeChanged(const PlaylistSequence::RepeatMode mode);

 Q_SIGNALS:
  void ShowNowPlaying();
  void ShowLyrics();
  void ShowQueue();
  void ShowOutputSettings();

 protected:
  bool eventFilter(QObject *object, QEvent *event) override;

 private:
  QToolButton *IconButton(const QString &icon, const QString &tooltip, const int size = 36);
  void SetIcon(QToolButton *button, const QString &icon);
  void UpdatePlayPause(const bool playing);

  Application *app_;
  Actions actions_;
  PlaylistSequence *sequence_;
  QWidget *analyzer_;

  QLabel *cover_;
  QLabel *title_;
  QLabel *artist_;
  QLabel *badge_;
  QToolButton *heart_;
  QToolButton *shuffle_;
  QToolButton *previous_;
  QToolButton *play_pause_;
  QToolButton *next_;
  QToolButton *repeat_;
  QToolButton *lyrics_;
  QToolButton *queue_;
  QToolButton *device_;
  QToolButton *more_;
  QToolButton *volume_icon_;
  QSlider *volume_;
  QMenu *more_menu_;
  QAction *show_analyzer_;
  QImage cover_image_;
};

}  // namespace RyTunes

#endif  // RYTUNESPLAYERBAR_H
