#!/usr/bin/env python3
# ryTunes asset generator.
# Renders the Lucide stroke icons (ISC license) and the control images (switches, checkboxes, radios, arrows) used by the ryTunes Dark theme
# into data/rytunes, at 1x and 2x (@2x) so they stay sharp at 150% and 200% scaling.
# PNGs are used instead of SVGs so the theme doesn't depend on Qt's SVG image plugin being deployed.
#
# Usage: make_assets.py <lucide-static/icons directory>
#   (npm pack lucide-static && tar xzf lucide-static-*.tgz gives package/icons)
# Requires: pip install cairosvg cairocffi

import io
import math
import os
import re
import sys

import cairocffi as cairo
import cairosvg

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
OUT = os.path.join(ROOT, 'data', 'rytunes')

# Colors from the design tokens (tokens.json).
TEXT_SECONDARY = '#A6A6AD'
TEXT_TERTIARY = '#8A8A92'
WHITE = '#FFFFFF'
BLACK = '#000000'
ACCENT = '#FF3B4E'
SWITCH_OFF = '#3A3A40'
INPUT = '#141417'
BORDER_STRONG = '#3A3A40'

# Icon name in ryTunes -> Lucide icon name.
ICONS = {
  'home': 'house',
  'youtube': 'compass',
  'radio': 'radio',
  'playlists': 'list-music',
  'albums': 'disc-3',
  'tracks': 'music',
  'artists': 'user',
  'files': 'folder',
  'devices': 'smartphone',
  'context': 'sparkles',
  'queue': 'list-ordered',
  'smart-newest': 'clock',
  'smart-most-played': 'chart-no-axes-column',
  'smart-never-played': 'circle-slash',
  'smart-favourite': 'heart',
  'smart-default': 'list-music',
  'settings': 'sliders-horizontal',
  'collapse': 'chevrons-left',
  'back': 'chevron-left',
  'forward': 'chevron-right',
  'search': 'search',
  'shuffle': 'shuffle',
  'previous': 'skip-back',
  'next': 'skip-forward',
  'play': 'play',
  'pause': 'pause',
  'stop': 'square',
  'repeat': 'repeat',
  'repeat-one': 'repeat-1',
  'lyrics': 'mic-vocal',
  'device': 'monitor-speaker',
  'volume': 'volume-2',
  'volume-muted': 'volume-x',
  'grid': 'layout-grid',
  'list': 'list',
  'columns': 'columns-3',
  'add': 'plus',
  'open': 'folder-open',
  'save': 'save',
  'undo': 'undo-2',
  'redo': 'redo-2',
  'clear': 'trash-2',
  'pane': 'panel-left',
  'more': 'ellipsis',
  'menu': 'menu',
  'filter': 'list-filter',
  'close': 'x',
  'check': 'check',
  'download': 'arrow-down-to-line',
  'heart': 'heart',
  'add-to-playlist': 'list-plus',
  'upload': 'upload',
  'refresh': 'refresh-cw',
  'sort': 'arrow-down-a-z',
  'external': 'external-link',
  'edit': 'pencil',
  'chevron-down': 'chevron-down',
}

# Icons drawn filled instead of stroked (transport glyphs).
FILLED = {'play', 'pause', 'previous', 'next', 'stop', 'heart-filled'}


def svg_icon(lucide_dir, lucide_name, color, size, filled=False, stroke_width=2.0):

  with open(os.path.join(lucide_dir, lucide_name + '.svg'), encoding='utf-8') as f:
    svg = f.read()
  svg = re.sub(r'<!--.*?-->', '', svg, flags=re.S)
  svg = svg.replace('stroke="currentColor"', 'stroke="%s"' % color)
  svg = re.sub(r'stroke-width="[0-9.]+"', 'stroke-width="%s"' % stroke_width, svg)
  if filled:
    svg = svg.replace('fill="none"', 'fill="%s"' % color, 1)
  return cairosvg.svg2png(bytestring=svg.encode('utf-8'), output_width=size, output_height=size)


def write(path, data):

  os.makedirs(os.path.dirname(path), exist_ok=True)
  with open(path, 'wb') as f:
    f.write(data)


def make_icons(lucide_dir):

  variants = {
    '': TEXT_SECONDARY,      # Normal.
    '-active': WHITE,        # Hover, selected, playing.
    '-accent': ACCENT,       # Shuffle and repeat when on, heart when loved.
    '-dark': BLACK,          # On the white play button.
  }
  for name, lucide_name in ICONS.items():
    filled = name in FILLED
    for suffix, color in variants.items():
      if suffix == '-dark' and name not in ('play', 'pause'):
        continue
      for scale in (1, 2):
        png = svg_icon(lucide_dir, lucide_name, color, 20 * scale, filled=filled)
        write(os.path.join(OUT, 'icons', '%s%s%s.png' % (name, suffix, '' if scale == 1 else '@2x')), png)
  # A filled heart for loved tracks.
  for scale in (1, 2):
    write(os.path.join(OUT, 'icons', 'heart-filled-accent%s.png' % ('' if scale == 1 else '@2x')), svg_icon(lucide_dir, 'heart', ACCENT, 20 * scale, filled=True))


def hex_rgb(color):
  color = color.lstrip('#')
  return tuple(int(color[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


def rounded_rect(c, x, y, w, h, r):
  c.new_path()
  c.arc(x + w - r, y + r, r, -math.pi / 2, 0)
  c.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
  c.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
  c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi)
  c.close_path()


def surface_png(width, height, scale, draw):

  surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, width * scale, height * scale)
  c = cairo.Context(surface)
  c.scale(scale, scale)
  draw(c)
  buf = io.BytesIO()
  surface.write_to_png(buf)
  return buf.getvalue()


def save_control(name, width, height, draw):
  for scale in (1, 2):
    write(os.path.join(OUT, 'controls', '%s%s.png' % (name, '' if scale == 1 else '@2x')), surface_png(width, height, scale, draw))


def make_controls():

  # Toggle switch, 38x22 track with a 16px knob (tokens: size.switch).
  def switch(on, alpha):
    def draw(c):
      c.push_group()
      rounded_rect(c, 0, 0, 38, 22, 11)
      c.set_source_rgb(*hex_rgb(ACCENT if on else SWITCH_OFF))
      c.fill()
      knob_x = 38 - 3 - 8 if on else 3 + 8
      c.arc(knob_x, 11, 8, 0, 2 * math.pi)
      c.set_source_rgb(1, 1, 1)
      c.fill()
      c.pop_group_to_source()
      c.paint_with_alpha(alpha)
    return draw
  save_control('switch-on', 38, 22, switch(True, 1.0))
  save_control('switch-off', 38, 22, switch(False, 1.0))
  save_control('switch-on-disabled', 38, 22, switch(True, 0.4))
  save_control('switch-off-disabled', 38, 22, switch(False, 0.4))

  # Checkbox for item views and menus, 18x18.
  def check(on, alpha, partial=False):
    def draw(c):
      c.push_group()
      rounded_rect(c, 0.5, 0.5, 17, 17, 4)
      if on or partial:
        c.set_source_rgb(*hex_rgb(ACCENT))
        c.fill()
        c.set_source_rgb(1, 1, 1)
        c.set_line_width(2.2)
        c.set_line_cap(cairo.LINE_CAP_ROUND)
        c.set_line_join(cairo.LINE_JOIN_ROUND)
        if partial:
          c.move_to(5, 9)
          c.line_to(13, 9)
        else:
          c.move_to(4.5, 9.5)
          c.line_to(7.5, 12.5)
          c.line_to(13.5, 5.5)
        c.stroke()
      else:
        c.set_source_rgb(*hex_rgb(INPUT))
        c.fill_preserve()
        c.set_source_rgb(*hex_rgb(BORDER_STRONG))
        c.set_line_width(1)
        c.stroke()
      c.pop_group_to_source()
      c.paint_with_alpha(alpha)
    return draw
  save_control('check-on', 18, 18, check(True, 1.0))
  save_control('check-off', 18, 18, check(False, 1.0))
  save_control('check-partial', 18, 18, check(False, 1.0, partial=True))
  save_control('check-on-disabled', 18, 18, check(True, 0.4))
  save_control('check-off-disabled', 18, 18, check(False, 0.4))

  # Radio, 18x18: an accent ring with a white dot when selected.
  def radio(on, alpha):
    def draw(c):
      c.push_group()
      if on:
        c.arc(9, 9, 8.5, 0, 2 * math.pi)
        c.set_source_rgb(*hex_rgb(ACCENT))
        c.fill()
        c.arc(9, 9, 3.5, 0, 2 * math.pi)
        c.set_source_rgb(1, 1, 1)
        c.fill()
      else:
        c.arc(9, 9, 8, 0, 2 * math.pi)
        c.set_source_rgb(*hex_rgb(INPUT))
        c.fill_preserve()
        c.set_source_rgb(*hex_rgb(BORDER_STRONG))
        c.set_line_width(1.2)
        c.stroke()
      c.pop_group_to_source()
      c.paint_with_alpha(alpha)
    return draw
  save_control('radio-on', 18, 18, radio(True, 1.0))
  save_control('radio-off', 18, 18, radio(False, 1.0))
  save_control('radio-on-disabled', 18, 18, radio(True, 0.4))
  save_control('radio-off-disabled', 18, 18, radio(False, 0.4))

  # Small chevrons for combo boxes, spin boxes, tree branches and menus.
  def chevron(direction, color):
    def draw(c):
      c.set_source_rgb(*hex_rgb(color))
      c.set_line_width(1.6)
      c.set_line_cap(cairo.LINE_CAP_ROUND)
      c.set_line_join(cairo.LINE_JOIN_ROUND)
      points = {
        'down': [(3.5, 5.5), (6, 8), (8.5, 5.5)],
        'up': [(3.5, 7.5), (6, 5), (8.5, 7.5)],
        'right': [(5, 3.5), (7.5, 6), (5, 8.5)],
        'left': [(7, 3.5), (4.5, 6), (7, 8.5)],
      }[direction]
      c.move_to(*points[0])
      for point in points[1:]:
        c.line_to(*point)
      c.stroke()
    return draw
  for direction in ('down', 'up', 'right', 'left'):
    save_control('chevron-%s' % direction, 12, 12, chevron(direction, TEXT_SECONDARY))
    save_control('chevron-%s-active' % direction, 12, 12, chevron(direction, WHITE))


def make_qrc():

  # data/rytunes.qrc lists every file under data/rytunes.
  data_dir = os.path.dirname(OUT)
  files = []
  for root, _dirs, names in os.walk(OUT):
    for name in names:
      if name.endswith('.qss') or name.endswith('.png') or name.endswith('.ttf') or name.endswith('.otf') or name.endswith('.txt') or name.endswith('.svg'):
        files.append(os.path.relpath(os.path.join(root, name), data_dir).replace(os.sep, '/'))
  lines = ['<!DOCTYPE RCC>', '<RCC version="1.0">', '  <qresource prefix="/">']
  lines += ['    <file>%s</file>' % f for f in sorted(files)]
  lines += ['  </qresource>', '</RCC>', '']
  with open(os.path.join(data_dir, 'rytunes.qrc'), 'w', encoding='utf-8') as f:
    f.write('\n'.join(lines))


def main():

  if len(sys.argv) != 2:
    print(__doc__ or 'usage: make_assets.py <lucide icons dir>')
    sys.exit(1)
  make_icons(sys.argv[1])
  make_controls()
  make_qrc()
  print('Assets written to', OUT)


if __name__ == '__main__':
  main()
