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

#ifndef RYTUNESBACKDROP_H
#define RYTUNESBACKDROP_H

#include <QWidget>
#include <QColor>
#include <QPair>
#include <QImage>

class QVariantAnimation;

namespace RyTunes {

// Two colours for the backdrop glow.
using GradientColors = QPair<QColor, QColor>;

// The background behind the top bar and the pages: black with a soft two-colour glow from the top.
// The glow is warm by default; album, artist and Now Playing pages set colours taken from the cover, and the colours cross-fade.
class Backdrop : public QWidget {
  Q_OBJECT

 public:
  explicit Backdrop(QWidget *parent = nullptr);

  static GradientColors WarmColors();
  // The two most prominent colours of a cover, brightened or darkened to glow on black. Falls back to the warm colours for grey covers.
  static GradientColors ColorsFromImage(const QImage &image);

  void SetColors(const GradientColors &colors);
  void SetWarm() { SetColors(WarmColors()); }

 protected:
  void paintEvent(QPaintEvent *e) override;

 private:
  GradientColors from_;
  GradientColors to_;
  qreal progress_;
  QVariantAnimation *animation_;
};

}  // namespace RyTunes

#endif  // RYTUNESBACKDROP_H
