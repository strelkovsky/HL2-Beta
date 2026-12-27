# EP3. Сборка и проверки

[Карты, управление и испытания](EP3_GUIDE.md) собраны в одном справочнике. При добавлении карты, команды или клавиши обновляйте этот файл. Оба установщика копируют его в `build/EP3_GUIDE.md` рядом с батниками.

Запуск отдельной копии полигона доступен через [play_ep3_range.cmd](play_ep3_range.cmd). Основной мод хранит DLL, ресурсы, настройки и сохранения в `build/EP3`.

## Установка карт Рейвенхольма

Для повторной установки оставьте в `build/qa_ice/ravenholm` исходный ZIP Project Beta под именем `projectbeta-136.archive` и файлы SteamCMD в `steamcmd/steamapps/workshop/content/4000` в подкаталогах по ID публикаций. После сборки DLL Debug в `build/qa_ice/Debug` запустите `tools/install_ep3_ravenholm.ps1`. Копии BSP 19 создаются из архивов заново. Исходные карты остаются в архивах.

Фоновая проверка `tools/test_icegun.ps1 -Ravenholm` запускает установленные карты без мыши и звука. Она проверяет появление и разрушение льда, получение материала и расход заряда при выстреле. Перед проверкой закройте игру.

## Сборка и проверки

В подготовленной изолированной копии нужны клиент и сервер ветки CancelledEpisodes, скрипты оружия, звуки, HUD и смонтированный контент Orange Box. Для сборки нужны Python 3, инструменты Half-Life 2 в Steam и Blender 5.2. Первая сборка моделей автоматически создаёт отсутствующие сцены. Установка по умолчанию использует согласованные DLL из `build/qa_ice/Debug`. Перед тестами закройте только игру этого профиля. Тесты запускаются без звука и мыши.

```powershell
.\tools\build_ep3_range.ps1
.\tools\build_ep3_models.ps1
.\tools\install_ep3.ps1
.\tools\test_ep3_guide.ps1
.\tools\test_icegun.ps1 -Range
.\tools\test_icegun.ps1 -Blob
.\tools\test_icegun.ps1
```

VMF находится в `build/qa_ice/map`, а BSP в `build/qa_ice/game/hl2/maps`. Команды `ep3_status`, `ep3_refill` и `ep3_targets` работают на полигоне.

## Визуальные прототипы

Скрипты [Ice Gun](blender_cryo.py) и [Weaponizer](blender_weaponizer.py) создают самостоятельные концепты в Blender 5.2. Запуск через `blender -b -t 6 -P tools/blender_cryo.py` или `blender -b -t 6 -P tools/blender_weaponizer.py` пересоздаёт BLEND и PNG в `build/qa_ice/art`. Сохраните правки в отдельных файлах перед повторной генерацией. Для переноса изменений из BLEND запустите `build_ep3_models.ps1` и `install_ep3.ps1`. Экспортёр создаёт игровой скелет, подвижные детали, семь анимаций на вид от первого лица, упрощённые модели для мира и атлас VTF с подсветкой. Звуки пока взяты из Orange Box. Стрелка и лампы на корпусах декоративные.

Это адаптации прототипов. Например, у телепорта перемещение мгновенное, а Weaponizer использует упрощённые струи и дробь. Визуальные ориентиры можно посмотреть в [галерее Weaponizer](https://www.combineoverwiki.net/wiki/Weaponizer) и [документальном фильме Valve](https://www.youtube.com/watch?v=YCjNT9qGjh4&t=6812s).
