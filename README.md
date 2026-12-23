# FINAL FANTASY RESONANCE - Resonance Crystal Tablet (Mod-Menu)

[Русский ↓](#user-content-ru)

![Cover](media/cover_wide.png)

Crystal-styled overlay and toolset for **FINAL FANTASY RESONANCE** (verified on v1.0.1.0, UE 5.6.1). Switch between English and Russian right inside the overlay, collapse it into a slim right-edge battle dock on `F2`, spawn any of the 26 Visions or 561 items, and back up local save slots without touching game binaries.

## Download

- [Latest Release on GitHub](https://github.com/neoru-droid/final-fantasy-resonance-mod-ru/releases/latest) - includes bilingual Mod-Menu (`FinalFantasyResonance-ModMenu-v1.0.2.zip`), EN-only edition (`FinalFantasyResonance-ModMenu-EN-v1.0.2.zip`), Cheat Engine tables (RU / EN v1.1), and 2 Chapter 1 Starter Saves.
- [All packages, demo video and screenshots](https://neoru-droid.com/en/games/final-fantasy-resonance/)

## Features

- **Combat & Resonance (`F1` / `L3+R3`):** God Mode, Infinite MP, 1-hit Enemy Stagger & Sweeping Stagger, Instant 200% Limit Burst charge, Ally Damage / EXP / Vision MRP / Gil multipliers, and 100% Drop & Steal rate.
- **Compact Battle Dock (`F2`):** Slim right-edge panel for quick seals and instant party heal mid-battle.
- **Live Item & Vision Spawner:** Instant search across 561 items and all 26 Visions, starter potion & magicite kits, and full Vision unlock with max mastery rank.
- **World & Party:** Game speed control (`x1.0`..`x4.0`), no random encounters, DLC/bestiary unlock, instant battle victory, and panic rollback (`Alt+0`).
- **Save Backup Manager:** One-click backup and restore for local Steam save slots.

## Installation

### Windows
1. Download `FinalFantasyResonance-ModMenu-v1.0.2.zip` (or `FinalFantasyResonance-ModMenu-EN-v1.0.2.zip` for English only) from [Releases](https://github.com/neoru-droid/final-fantasy-resonance-mod-ru/releases/latest).
2. Extract `FFRS/Binaries/Win64/winhttp.dll` into `<Game Folder>/FFRS/Binaries/Win64/` next to `FFRS-Win64-Shipping.exe`.
3. Launch the game and press `F1` (`L3+R3` on gamepad) for the Crystal Tablet, or `F2` for the compact battle dock.

### Steam Deck / Linux (Proton)
1. Extract the archive and run `bash install-steamdeck.sh`.
2. Add to Steam Launch Options:
   ```
   WINEDLLOVERRIDES="winhttp=n,b" %command%
   ```

### Uninstall
Close the game and remove `winhttp.dll` (and `ffrs_mod.ini` if saved) from `FFRS/Binaries/Win64/`.

## Screenshots

![Resonance Crystal Tablet in battle (RU)](media/gallery/01_crystal_tablet_ru.png)
![Live English interface switch in battle](media/gallery/02_crystal_tablet_en.png)
![Spawner for 26 Visions and 561 items](media/gallery/03_spawner_visions.png)
![Compact right-edge battle dock on F2](media/gallery/04_compact_battle_dock_f2.png)

---

<a id="user-content-ru"></a>

# FINAL FANTASY RESONANCE - Кристальная Скрижаль Резонанса (Мод-меню)

Панель инструментов для **FINAL FANTASY RESONANCE** (проверено на v1.0.1.0, UE 5.6.1) с переключением языка прямо в окне, выдвижной боевой панелью по `F2`, живым спавнером всех 26 Видений и 561 предмета и локальным менеджером резервных копий сохранений. Работает совместно с моим русификатором и не изменяет исходные файлы игры.

## Скачать

- [Последний релиз на GitHub](https://github.com/neoru-droid/final-fantasy-resonance-mod-ru/releases/latest) - архивы мод-меню, таблицы Cheat Engine и 2 стартовых сохранения на начало Главы 1 (Замок Грандшелт).
- [Страница игры, видео-демо и все сборки](https://neoru-droid.com/games/final-fantasy-resonance/)
- [Поддержать проект на Boosty](https://boosty.to/cd_tixo)

## Возможности

- **Бой и Резонанс (`F1` / `L3+R3`):** режим Бога, бесконечная мана (MP), оглушение врагов с 1 удара, полный заряд Прорыва предела (200% LB), множители урона, опыта (EXP), очков мастерства Видений (MRP), Гил и 100% шанс дропа.
- **Компактная боевая панель (`F2`):** узкая выдвижная панель у правого края экрана для быстрого включения печатей и лечения прямо в бою.
- **Спавнер предметов и Видений:** живой поиск по русским и английским названиям (561 предмет и все 26 Видений), быстрые наборы зелий и магицита, открытие всех Видений с максимальным рангом мастерства.
- **Мир и отряд:** управление скоростью игры (`x1.0`..`x4.0`), отключение случайных боёв, разблокировка DLC-наград и анализа бестиария, победа в текущем бою и сброс всех флагов по `Alt+0`.
- **Менеджер сохранений:** резервное копирование и восстановление локальных сейвов в один клик прямо из окна меню.

## Установка

### Windows
1. Скачайте архив `FinalFantasyResonance-ModMenu-v1.0.2.zip` со страницы [Releases](https://github.com/neoru-droid/final-fantasy-resonance-mod-ru/releases/latest).
2. Распакуйте `FFRS/Binaries/Win64/winhttp.dll` в папку `<папка игры>/FFRS/Binaries/Win64/` рядом с `FFRS-Win64-Shipping.exe`.
3. Запустите игру и нажмите `F1` (или `L3+R3` на геймпаде), чтобы открыть Кристальную Скрижаль, либо `F2` для компактной панели.

### Steam Deck / Linux (Proton)
1. Распакуйте архив и выполните `bash install-steamdeck.sh`.
2. В параметрах запуска игры в Steam пропишите:
   ```
   WINEDLLOVERRIDES="winhttp=n,b" %command%
   ```

### Удаление
Закройте игру и удалите файл `winhttp.dll` (и `ffrs_mod.ini`, если сохраняли настройки) из папки `FFRS/Binaries/Win64/`.

## История обновлений

- **v1.0.2:** полностью устранены микрофризы на игровом потоке при закрытом окне и выключенных опциях (кэширование объектов UE5, ленивый опрос HUD и бэкофф инициализации), добавлен отложенный запуск GDI+ до первого открытия меню, защищён `ProcessEvent` и атомарное резервное копирование/восстановление сохранений, улучшена чистота EN-сборки.
- **v1.0.1:** исправлен множитель очков мастерства Видений (Vision MRP) после боя (масштабирование живого MRPointRate в таблице сложности с чистым откатом) и обновлены таблицы Cheat Engine до v1.1.
- **v1.0:** первый релиз мод-меню, таблиц Cheat Engine и 2 стартовых сохранений.
