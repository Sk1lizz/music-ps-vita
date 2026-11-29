# Vita Music

Музыкальный плеер для PS Vita (homebrew) в стиле Apple Music.
SDL2 + SoLoud.

## Возможности (v0.2)

- **Медиатека**: рекурсивное сканирование MP3 с карты памяти (`ux0:/music`),
  теги (название, исполнитель, альбом, жанр, номер трека; ID3v1/v2 с
  автодетектом cp1251), группировка «исполнители → альбомы → треки»
- **Обложки альбомов**: встроенные (ID3 APIC) или `cover.jpg`/`folder.jpg`
  рядом с файлами, кэш в `ux0:/data/sk1lizz/VitaMusic/covers/`
- **Кнопки на медиатеке**: «▶ Воспроизвести всё» и «⇄ Вперемешку»
- **Shuffle**: кнопками, а также Select (переключение в любой момент)
- **Плейлисты**: создание, переименование, своя обложка (выбор картинки с
  карты), добавление/удаление треков. Хранятся в
  `ux0:/data/sk1lizz/VitaMusic/playlists/`
- **Мини-плеер** на всех экранах: обложка, название, время, play/pause, skip;
  тап по панели — полноэкранный плеер
- **Полноэкранный плеер**: обложка на весь экран, полоса времени на всю
  ширину (перемотка пальцем), кнопки prev/play-pause/next
- **Двойное управление**: физические кнопки + сенсор, одновременно
- **Фоновое воспроизведение**: музыка продолжает играть при выключенном
  экране (кнопка питания) и когда приложение свёрнуто по кнопке PS —
  через системный BGM-порт (`sceAppMgrAcquireBgmPort`), как стоковый
  музыкальный плеер

> Полное закрытие приложения (смахивание пузыря в LiveArea) убивает
> процесс — после этого воспроизведение невозможно ни в одном homebrew.
> Это ограничение системы.

## Управление

### PS Vita

| Кнопка | Действие |
|---|---|
| Стрелки / левый стик | навигация по интерфейсу |
| Cross (✕) | подтвердить / активировать выделенное |
| Circle (O) | назад |
| Square (□) | в альбоме — добавить трек в плейлист; в плейлисте — удалить трек; в списке плейлистов — переименовать |
| Triangle (△) | переключить вкладку Медиатека ↔ Плейлисты |
| L / R | предыдущий / следующий трек |
| Start | открыть / закрыть полноэкранный плеер |
| Select | shuffle вкл/выкл |
| ↑ / ↓ в полноэкранном плеере | громкость |
| Тап по строке | открыть / играть |
| Тап по прогресс-бару | перемотка |
| Тап по мини-плееру | полноэкранный плеер |

### Клавиатура (десктоп-сборка)

Стрелки/Enter/Backspace/S/T/N/P/F/O/Esc · мышь · колесо — листание.

## Сборка под PS Vita

```sh
export VITASDK=/Users/ruslan/Documents/vitasdk   # твой путь
export PATH="$VITASDK/bin:$PATH"
python3 tools/gen_assets.py                  # LiveArea-арт (один раз)
cmake -S . -B build-vita \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-vita -j$(sysctl -n hw.ncpu)
```

Результат: `build-vita/vita_music_player.vpk` — установить через VitaShell,
музыку положить в `ux0:/music`.

## Сборка и запуск на macOS (для отладки UI)

```sh
brew install sdl2 sdl2_ttf sdl2_image sdl2_mixer pkgconf
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host -j$(sysctl -n hw.ncpu)
./build-host/vita_music_player [папка с музыкой]   # по умолчанию ~/Music
```

## Установка VitaSDK (macOS)

```sh
git clone https://github.com/vitasdk/vdpm /tmp/vdpm
cd /tmp/vdpm && ./bootstrap-vitasdk.sh --install-dir "$HOME/Documents/vitasdk"
vdpm install sdl2 sdl2_ttf sdl2_image soloud
```

## Структура

```
src/main.cpp        — инициализация, главный цикл, ввод, диалоги
src/screens.*       — экраны: Медиатека, Альбомы, Трек, Плейлисты, Плеер
src/library.*       — сканер MP3 и структуры библиотеки
src/playlists.*     — хранилище плейлистов
src/tags.*          — ID3v1/v2, Vorbis Comments, cp1251, жанры, обложки
src/player.*        — аудио-бэкенд (SoLoud на Vita, SDL2_mixer на десктопе)
src/ui.*            — текст, кнопки, кэши текстур
src/ime.*           — экранная клавиатура Vita (IME dialog)
assets/fonts/       — DejaVu Sans (кириллица)
assets/sce_sys/     — LiveArea (icon0, pic0, bg, startup, template.xml)
tools/gen_assets.py — генератор заглушек LiveArea-арта
```

## Roadmap

- [x] v0.1.0-mvp: браузер файлов, базовое воспроизведение
- [x] v0.2.0: медиатека (исполнители/альбомы/треки), плейлисты,
      полноэкранный плеер, shuffle, двойное управление
- [x] v0.2.1: фоновое воспроизведение (BGM-порт: выключенный экран,
      свёрнутое приложение)
- [ ] Эквилайзер / эффекты SoLoud
- [ ] Кэш просканированной библиотеки (быстрый запуск)
- [ ] FLAC/OGG в медиатеке, обложки из FLAC/OGG
