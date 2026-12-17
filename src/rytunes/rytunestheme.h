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

#ifndef RYTUNESTHEME_H
#define RYTUNESTHEME_H

#include <QString>
#include <QColor>
#include <QFont>
#include <QPalette>

// The ryTunes Dark theme: Fusion style, a dark palette, the bundled Inter font and a stylesheet, all from the design tokens.
// It's one of the styles in Settings > Appearance > Style, and the default. Choosing any other style gives the classic look back.
namespace RyTunes::Theme {

// The value stored in the Appearance "style" setting.
// Minimum playlist row height in pixels.
constexpr int kPlaylistRowHeight = 32;

constexpr char kStyleName[] = "ryTunes Dark";

// Design tokens used in code, the rest are in data/rytunes/rytunes-dark.qss.
namespace Color {
inline const QColor kApp{0x00, 0x00, 0x00};
inline const QColor kSidebar{0x22, 0x22, 0x22};
inline const QColor kSidebarItemActive{0x09, 0x09, 0x0A};
inline const QColor kPanel{0x0B, 0x0B, 0x0D};
inline const QColor kCard{0x0E, 0x0E, 0x10};
inline const QColor kInput{0x14, 0x14, 0x17};
inline const QColor kControl{0x1C, 0x1C, 0x20};
inline const QColor kControlActive{0x2A, 0x2A, 0x2F};
inline const QColor kRowPlaying{0x10, 0x10, 0x13};
inline const QColor kBorderSubtle{0x18, 0x18, 0x1B};
inline const QColor kBorderCard{0x1C, 0x1C, 0x20};
inline const QColor kBorderStrong{0x26, 0x26, 0x2B};
inline const QColor kTableRowBorder{0x12, 0x12, 0x15};
inline const QColor kTextPrimary{0xFF, 0xFF, 0xFF};
inline const QColor kTextSecondary{0xA6, 0xA6, 0xAD};
inline const QColor kTextTertiary{0x8A, 0x8A, 0x92};
inline const QColor kTextInactive{0x5E, 0x5E, 0x66};
inline const QColor kAccent{0xFF, 0x3B, 0x4E};
inline const QColor kAccentBadgeText{0xFF, 0x6B, 0x78};
inline const QColor kAccentBadgeBg{0xFF, 0x3B, 0x4E, 41};
inline const QColor kTrackInactive{0x2A, 0x2A, 0x2F};
inline const QColor kQualityBadgeBg{0x1D, 0x1D, 0x21};
inline const QColor kQualityBadgeText{0xCF, 0xCF, 0xD4};
}  // namespace Color

// True when the style setting selects the theme. An empty setting means the default, which is the theme.
bool IsThemeStyle(const QString &style_setting);

// True while the theme is applied.
bool IsActive();

// Makes the theme the selected style once, for settings saved before ryTunes Dark existed.
void MigrateDefaultStyle();

// Applies the theme to the whole application. Call it after QApplication is created.
void Apply();

// Removes the theme and goes back to the given style, palette and font.
void Remove(const QString &style, const QPalette &palette, const QFont &font);

QPalette Palette();

// Inter at the given pixel size and weight, falling back to Segoe UI and the system font.
QFont Font(const int pixel_size, const QFont::Weight weight = QFont::Normal);

// Path of a theme icon, like "home", "home-active" or "shuffle-accent", in the resources.
QString IconPath(const QString &name);

}  // namespace RyTunes::Theme

#endif  // RYTUNESTHEME_H
