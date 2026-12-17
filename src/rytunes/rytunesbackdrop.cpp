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

#include <algorithm>

#include <QPainter>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QVariantAnimation>
#include <QEasingCurve>
#include <QList>

#include "rytunesbackdrop.h"

namespace RyTunes {

namespace {

constexpr int kFadeMsec = 450;

QColor Mix(const QColor &a, const QColor &b, const qreal t) {
  return QColor::fromRgbF(static_cast<float>(a.redF() + (b.redF() - a.redF()) * t), static_cast<float>(a.greenF() + (b.greenF() - a.greenF()) * t), static_cast<float>(a.blueF() + (b.blueF() - a.blueF()) * t));
}

// Keeps a colour vivid enough to read as a glow on black, but not loud.
QColor Tame(const QColor &color) {
  float h = 0, s = 0, v = 0, a = 0;
  color.getHsvF(&h, &s, &v, &a);
  if (h < 0) h = 0;
  s = std::clamp(s, 0.45F, 0.85F);
  v = std::clamp(v, 0.45F, 0.70F);
  return QColor::fromHsvF(h, s, v);
}

}  // namespace

Backdrop::Backdrop(QWidget *parent)
    : QWidget(parent),
      from_(WarmColors()),
      to_(WarmColors()),
      progress_(1.0),
      animation_(new QVariantAnimation(this)) {

  setObjectName(QStringLiteral("rtBackdrop"));
  setAttribute(Qt::WA_OpaquePaintEvent, true);
  animation_->setDuration(kFadeMsec);
  animation_->setStartValue(0.0);
  animation_->setEndValue(1.0);
  animation_->setEasingCurve(QEasingCurve::InOutQuad);
  QObject::connect(animation_, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
    progress_ = value.toReal();
    update();
  });

}

GradientColors Backdrop::WarmColors() {
  // Ember orange into a deep wine red.
  return qMakePair(QColor(0xC2, 0x5A, 0x1E), QColor(0x7A, 0x1E, 0x3A));
}

GradientColors Backdrop::ColorsFromImage(const QImage &image) {

  if (image.isNull()) return WarmColors();

  // Hue buckets over a small copy, weighted by saturation so the colourful parts win over the greys.
  const QImage small = image.scaled(32, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
  constexpr int kBuckets = 24;
  double weight[kBuckets] = {};
  double r[kBuckets] = {}, g[kBuckets] = {}, b[kBuckets] = {};
  double total = 0;
  for (int y = 0; y < small.height(); ++y) {
    for (int x = 0; x < small.width(); ++x) {
      const QColor color(small.pixel(x, y));
      float h = 0, s = 0, v = 0, a = 0;
      color.getHsvF(&h, &s, &v, &a);
      if (h < 0 || v < 0.12F) continue;
      const double w = s * s * (0.3 + v);
      const int bucket = std::min(kBuckets - 1, static_cast<int>(h * kBuckets));
      weight[bucket] += w;
      r[bucket] += color.redF() * w;
      g[bucket] += color.greenF() * w;
      b[bucket] += color.blueF() * w;
      total += w;
    }
  }
  // Mostly grey covers keep the warm glow.
  if (total < 12.0) return WarmColors();

  QList<int> order;
  for (int i = 0; i < kBuckets; ++i) order << i;
  std::sort(order.begin(), order.end(), [&weight](const int a, const int c) { return weight[a] > weight[c]; });
  auto color_of = [&](const int i) { return QColor::fromRgbF(static_cast<float>(r[i] / weight[i]), static_cast<float>(g[i] / weight[i]), static_cast<float>(b[i] / weight[i])); };

  const QColor first = Tame(color_of(order[0]));
  // The second colour is the next bucket at least a few hues away, or a darker shift of the first.
  QColor second;
  for (int i = 1; i < kBuckets; ++i) {
    const int distance = std::min(std::abs(order[i] - order[0]), kBuckets - std::abs(order[i] - order[0]));
    if (weight[order[i]] > weight[order[0]] * 0.15 && distance >= 3) {
      second = Tame(color_of(order[i]));
      break;
    }
  }
  if (!second.isValid()) {
    float h = 0, s = 0, v = 0, a = 0;
    first.getHsvF(&h, &s, &v, &a);
    second = QColor::fromHsvF(std::fmod(h + 0.94F, 1.0F), s, v * 0.7F);
  }
  return qMakePair(first, second);

}

void Backdrop::SetColors(const GradientColors &colors) {

  if (colors == to_) return;
  // Starts the fade from wherever the current one is.
  from_ = qMakePair(Mix(from_.first, to_.first, progress_), Mix(from_.second, to_.second, progress_));
  to_ = colors;
  progress_ = 0.0;
  animation_->stop();
  animation_->start();

}

void Backdrop::paintEvent(QPaintEvent *e) {

  Q_UNUSED(e)
  QPainter painter(this);
  painter.fillRect(rect(), Qt::black);

  const QColor first = Mix(from_.first, to_.first, progress_);
  const QColor second = Mix(from_.second, to_.second, progress_);
  const qreal w = width();
  const qreal h = height();

  // The first colour glows from the top left, the second from the top right, both fade out by mid-height.
  auto glow = [&painter, w, h](const QPointF &center, const qreal radius, const QColor &color, const int alpha) {
    QRadialGradient gradient(center, radius);
    QColor c = color;
    c.setAlpha(alpha);
    gradient.setColorAt(0.0, c);
    c.setAlpha(alpha / 3);
    gradient.setColorAt(0.5, c);
    c.setAlpha(0);
    gradient.setColorAt(1.0, c);
    painter.fillRect(QRectF(0, 0, w, h), gradient);
  };
  glow(QPointF(w * 0.18, -h * 0.12), std::max(w * 0.75, h * 0.8), first, 150);
  glow(QPointF(w * 0.88, -h * 0.05), std::max(w * 0.55, h * 0.6), second, 120);

  // A dark fade over the lower half keeps the text readable.
  QLinearGradient fade(0, 0, 0, h);
  fade.setColorAt(0.0, QColor(0, 0, 0, 0));
  fade.setColorAt(0.55, QColor(0, 0, 0, 120));
  fade.setColorAt(1.0, QColor(0, 0, 0, 210));
  painter.fillRect(rect(), fade);

}

}  // namespace RyTunes
