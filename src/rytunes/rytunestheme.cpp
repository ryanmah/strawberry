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

#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QStyle>
#include <QStringList>

#include "core/logging.h"
#include "core/settings.h"
#include "constants/appearancesettings.h"
#include "rytunestheme.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes::Theme {

namespace {

constexpr char kStyleSheet[] = ":/rytunes/rytunes-dark.qss";
constexpr char kMigratedKey[] = "rytunes_theme_migrated";

bool g_active = false;

void LoadFonts() {

  static bool loaded = false;
  if (loaded) return;
  loaded = true;

  const QStringList fonts{u"Inter-Regular"_s, u"Inter-Medium"_s, u"Inter-SemiBold"_s, u"Inter-Bold"_s, u"Inter-ExtraBold"_s};
  for (const QString &font : fonts) {
    if (QFontDatabase::addApplicationFont(u":/rytunes/fonts/"_s + font + u".ttf"_s) == -1) {
      qLog(Warning) << "ryTunes: could not load the font" << font;
    }
  }

}

QString ReadStyleSheet() {

  QFile file{QLatin1String(kStyleSheet)};
  if (!file.open(QIODevice::ReadOnly)) {
    qLog(Error) << "ryTunes: could not open the stylesheet" << kStyleSheet << file.errorString();
    return QString();
  }
  return QString::fromUtf8(file.readAll());

}

}  // namespace

bool IsThemeStyle(const QString &style_setting) {
  return style_setting.isEmpty() || style_setting == QLatin1String(kStyleName);
}

bool IsActive() { return g_active; }

void MigrateDefaultStyle() {

  Settings s;
  s.beginGroup(AppearanceSettings::kSettingsGroup);
  if (!s.value(kMigratedKey, false).toBool()) {
    // Strawberry saves "default" when the settings dialog is closed with OK, so an existing install would never see the new theme.
    const QString style = s.value(AppearanceSettings::kStyle).toString();
    if (style.isEmpty() || style.compare("default"_L1, Qt::CaseInsensitive) == 0) {
      s.setValue(AppearanceSettings::kStyle, QLatin1String(kStyleName));
    }
    s.setValue(kMigratedKey, true);
  }
  s.endGroup();

}

QFont Font(const int pixel_size, const QFont::Weight weight) {

  LoadFonts();
  QFont font;
  font.setFamilies(QStringList() << u"Inter"_s << u"Segoe UI"_s << QApplication::font().family());
  font.setPixelSize(pixel_size);
  font.setWeight(weight);
  font.setHintingPreference(QFont::PreferVerticalHinting);
  return font;

}

QPalette Palette() {

  QPalette palette;

  auto set_all = [&palette](const QPalette::ColorRole role, const QColor &color) {
    palette.setColor(QPalette::Active, role, color);
    palette.setColor(QPalette::Inactive, role, color);
    palette.setColor(QPalette::Disabled, role, color);
  };

  set_all(QPalette::Window, Color::kApp);
  set_all(QPalette::WindowText, Color::kTextPrimary);
  set_all(QPalette::Base, Color::kApp);
  set_all(QPalette::AlternateBase, Color::kApp);
  set_all(QPalette::ToolTipBase, Color::kInput);
  set_all(QPalette::ToolTipText, Color::kTextPrimary);
  set_all(QPalette::PlaceholderText, Color::kTextTertiary);
  set_all(QPalette::Text, Color::kTextPrimary);
  set_all(QPalette::Button, Color::kControl);
  set_all(QPalette::ButtonText, Color::kTextPrimary);
  set_all(QPalette::BrightText, Color::kAccent);
  set_all(QPalette::Light, Color::kBorderStrong);
  set_all(QPalette::Midlight, Color::kBorderCard);
  set_all(QPalette::Mid, Color::kBorderSubtle);
  set_all(QPalette::Dark, Color::kPanel);
  set_all(QPalette::Shadow, Color::kApp);
  set_all(QPalette::Highlight, Color::kControl);
  set_all(QPalette::HighlightedText, Color::kTextPrimary);
  set_all(QPalette::Link, Color::kAccentBadgeText);
  set_all(QPalette::LinkVisited, Color::kAccentBadgeText);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
  set_all(QPalette::Accent, Color::kAccent);
#endif

  for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText}) {
    palette.setColor(QPalette::Disabled, role, Color::kTextInactive);
  }

  return palette;

}

QString IconPath(const QString &name) {
  return u":/rytunes/icons/"_s + name + u".png"_s;
}

void Apply() {

  LoadFonts();

  // Fusion follows stylesheets and palettes the most closely on every platform.
  if (QApplication::style()->name().compare("fusion"_L1, Qt::CaseInsensitive) != 0) {
    QApplication::setStyle(u"Fusion"_s);
  }
  QApplication::setPalette(Palette());
  QApplication::setFont(Font(13));
  qApp->setStyleSheet(ReadStyleSheet());
  g_active = true;

  qLog(Debug) << "ryTunes: theme applied";

}

void Remove(const QString &style, const QPalette &palette, const QFont &font) {

  qApp->setStyleSheet(QString());
  QApplication::setStyle(style);
  QApplication::setPalette(palette);
  QApplication::setFont(font);
  g_active = false;

}

}  // namespace RyTunes::Theme
