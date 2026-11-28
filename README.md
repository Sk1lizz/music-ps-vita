# Vita Music

Музыкальный плеер для PS Vita (homebrew). SDL2 + SoLoud.

## Возможности (MVP)

- Браузер файлов: по умолчанию `ux0:/music`, папки и треки
- Форматы: MP3, OGG, FLAC, WAV (декодеры встроены в SoLoud)
- Теги: ID3v1/v2 (в т.ч. cp1251 для русских тегов) + Vorbis Comments
- Обложки: встроенные (ID3 APIC) или `cover.jpg`/`folder.jpg` рядом с файлом
- Плейлисты `.m3u`
- Повторы: OFF / ALL / ONE
- Громкость, перемотка (кнопками и по тач-бару)
- Управление: кнопки + тачскрин
- LiveArea + упаковка в `.vpk` (vita_create_vpk)

## Управление

| Кнопка | Действие |
|---|---|
| Cross (X) / Enter | открыть папку / играть трек |
| Circle (O) / Backspace | вверх по папкам |
| Triangle / Space | play / pause |
| Square / S | стоп |
| L / P | предыдущий трек |
| R / N | следующий трек |
| ← / → | перемотка ±5 с |
| ↑ / ↓ | громкость (когда трек загружен) или выбор (когда ничего не играет) |
| Select / R | режим повтора |
| Start / Esc | выход |
| Тап по строке | открыть / играть |
| Тап/драг по прогресс-бару | перемотка |

## Сборка под PS Vita

```sh
export VITASDK=/Users/ruslan/vitasdk        # твой путь
export PATH="$VITASDK/bin:$PATH"
python3 tools/gen_assets.py                  # LiveArea-арт (один раз)
cmake -S . -B build-vita \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-vita -j$(sysctl -n hw.ncpu)
```

Результат: `build-vita/vita_music_player.vpk` — установить через VitaShell.

## Сборка и запуск на macOS (для отладки UI)

```sh
brew install sdl2 sdl2_ttf sdl2_image sdl2_mixer
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host -j$(sysctl -n hw.ncpu)
./build-host/vita_music_player [папка с музыкой]
```

## Установка VitaSDK (macOS)

```sh
git clone https://github.com/vitasdk/vdpm ~/vdpm
cd ~/vdpm && ./bootstrap-vitasdk.sh --install-dir "$HOME/vitasdk"
vdpm install sdl2 sdl2_ttf sdl2_image soloud
```

## Структура

```
src/main.cpp      — UI, ввод, главный цикл
src/player.{h,cpp}— аудио-бэкенд (SoLoud на Vita, SDL2_mixer на десктопе)
src/browser.*     — браузер файлов
src/tags.*        — чтение тегов (ID3v1/v2, Vorbis Comments, cp1251)
assets/fonts/     — DejaVu Sans (кириллица)
assets/sce_sys/   — LiveArea (icon0, pic0, bg, startup, template.xml)
tools/gen_assets.py — генератор заглушек LiveArea-арта
```

## Roadmap

- [x] MVP: браузер, плейлист, форматы MP3/OGG/FLAC/WAV, теги, обложки, VPK
- [ ] Фоновое проигрывание при блокировке экрана
- [ ] Эквилайзер / звуковые эффекты SoLoud
- [ ] Поиск по библиотеке, сохранение плейлистов
- [ ] FLAC-обложки (PICTURE-блок), OGG-обложки
