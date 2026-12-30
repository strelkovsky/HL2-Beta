# Консольные команды и переменные HL2 Beta

В справочнике **468 команд**, **1 051 переменная** и **12 дополнительных команд сервера** для HL2 под Windows. Имена собраны по проектам [HL2_Core_VS2022.sln](../src_main/HL2_Core_VS2022.sln) для Debug и Release. Повторные объявления одного имени объединены. Консольные псевдонимы из пользовательских конфигураций и команды отдельных редакторов сюда не входят.

## Указатель

**Команды** · [Управление](#команды-управление) · [A – B](#команды-a-b) · [C – D](#команды-c-d) · [E – H](#команды-e-h) · [I – L](#команды-i-l) · [M](#команды-m) · [N – Q](#команды-n-q) · [R – S](#команды-r-s) · [T – Z](#команды-t-z) · [Прямые команды сервера](#прямые-команды-сервера)

**Переменные** · [A – B](#переменные-a-b) · [C](#переменные-c) · [D – F](#переменные-d-f) · [G – L](#переменные-g-l) · [M](#переменные-m) · [N – P](#переменные-n-p) · [R](#переменные-r) · [S до sk](#переменные-s-до-sk) · [sk](#переменные-sk) · [S после sk](#переменные-s-после-sk) · [sv](#переменные-sv) · [T – Z](#переменные-t-z)

Для поиска точного имени в файле используйте Ctrl+F. Префикс помогает сузить поиск. Например, `mat_` относится к материалам, `r_` к отрисовке, `cl_` к клиенту, `sv_` к серверу, `sk_` к балансу игры.

## Как пользоваться консолью

Откройте игру с [аргументом запуска](command-line.md) `-console`. Команду вводите по имени с аргументами, переменную без значения — для просмотра, со значением — для изменения.

| Пример | Что произойдёт |
| --- | --- |
| `find shadow` | Найдёт совпадения в именах и встроенных описаниях команд и переменных загруженных модулей |
| `help cl_showfps` | Выведет текущее значение, доступную справку и флаги |
| `cvarlist mat_` | Покажет переменные с префиксом `mat_` |
| `cl_showfps 1` | Включит счётчик кадров в секунду |
| `revert cl_showfps` | Вернёт исходное значение счётчика |
| `differences` | Покажет изменения относительно исходных значений |
| `map d1_trainstation_01` | Начнёт игру на вокзале. Сначала сохраните текущую игру |

## Как читать таблицы

- **Код** ведёт к месту объявления. Д — движок, К — клиент, С — серверная игровая DLL, М — система материалов, Ш — библиотека шейдеров. Знак `+` объединяет модули, которые собирают один и тот же файл.
- **Исходное значение** берётся из конструктора `ConVar`. Кавычки `""` обозначают пустую строку. Для `developer` и `think_limit` через дробь даны Release / Debug. В скобках приведены границы, заданные в конструкторе. Конфигурации игры, карта и сервер могут изменить значение.
- **Метки** отражают явные [флаги объявления](../src_main/public/convar.h) и условия сборки. Прочерк означает отсутствие таких меток. Некоторые обработчики дополнительно проверяют права, наличие карты, режим игры или оборудование.

| Метка | Смысл |
| --- | --- |
| A | `FCVAR_ARCHIVE`. Значение сохраняется при записи конфигурации |
| C | `FCVAR_CHEAT`. В сетевой игре действуют ограничения `sv_cheats`. Отдельные команды проверяют его и в одиночной игре |
| R | `FCVAR_REPLICATED`. Сервер синхронизирует значение с клиентами |
| S | `FCVAR_SERVER`. Изменение серверной настройки сообщается игрокам |
| U | `FCVAR_USERINFO`. Значение входит в пользовательскую информацию клиента |
| P | `FCVAR_PROTECTED`. Значение скрывается при передаче другим игрокам |
| T | `FCVAR_PRINTABLEONLY`. Допустимы печатные символы |
| N | `FCVAR_NEVER_AS_STRING`. Переменная хранит числовое значение без обновления строковой копии |
| Debug | Объявление доступно только в отладочной конфигурации |
| Лок. | Объект создаётся при первом выполнении участка кода и может отсутствовать сразу после запуска |
| ? | В проверенных исходниках не найдено второго прямого обращения к переменной. Описание передаёт её назначение, фактический эффект не подтверждён |

Набор доступных имён зависит от загруженных DLL и состояния игры. Для проверки конкретной сборки загрузите карту и выполните `find` или `help` с нужным именем. Команда `cvarlist` показывает только переменные. Подробности есть в [обработчике команд](../src_main/engine/cmd.cpp) и [реализации консольных переменных](../src_main/engine/cvar.cpp).

## Команды Управление

При назначении клавише команды с плюсом движок при отпускании вызывает команду с минусом. Если ввели `+forward` вручную, остановите движение командой `-forward`.

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `+alt1` | Нажатие клавиши — дополнительное действие ALT1 | — | [К](../src_main/cl_dll/in_main.cpp#L1334) |
| `+attack` | Нажатие клавиши — основная атака | — | [К](../src_main/cl_dll/in_main.cpp#L1315) |
| `+attack2` | Нажатие клавиши — альтернативная атака | — | [К](../src_main/cl_dll/in_main.cpp#L1317) |
| `+back` | Нажатие клавиши — движение назад | — | [К](../src_main/cl_dll/in_main.cpp#L1299) |
| `+break` | Нажатие клавиши — отладочное прерывание при отпускании в Debug | — | [К](../src_main/cl_dll/in_main.cpp#L1346) |
| `+camdistance` | Нажатие клавиши — настройка расстояния до камеры мышью | — | [К](../src_main/cl_dll/in_camera.cpp#L668) |
| `+camin` | Нажатие клавиши — приближение камеры | — | [К](../src_main/cl_dll/in_camera.cpp#L659) |
| `+cammousemove` | Нажатие клавиши — управление камерой мышью | — | [К](../src_main/cl_dll/in_camera.cpp#L666) |
| `+camout` | Нажатие клавиши — отдаление камеры | — | [К](../src_main/cl_dll/in_camera.cpp#L661) |
| `+campitchdown` | Нажатие клавиши — наклон камеры вниз | — | [К](../src_main/cl_dll/in_camera.cpp#L653) |
| `+campitchup` | Нажатие клавиши — наклон камеры вверх | — | [К](../src_main/cl_dll/in_camera.cpp#L651) |
| `+camyawleft` | Нажатие клавиши — поворот камеры влево | — | [К](../src_main/cl_dll/in_camera.cpp#L655) |
| `+camyawright` | Нажатие клавиши — поворот камеры вправо | — | [К](../src_main/cl_dll/in_camera.cpp#L657) |
| `+commandermousemove` | Нажатие клавиши — перемещение мыши в режиме командира | — | [К](../src_main/cl_dll/in_main.cpp#L1287) |
| `+duck` | Нажатие клавиши — приседание | — | [К](../src_main/cl_dll/in_main.cpp#L1330) |
| `+forward` | Нажатие клавиши — движение вперёд | — | [К](../src_main/cl_dll/in_main.cpp#L1297) |
| `+graph` | Нажатие клавиши — показ сетевого графика | — | [К](../src_main/cl_dll/in_main.cpp#L1344) |
| `+jlook` | Нажатие клавиши — управление взглядом с джойстика | — | [К](../src_main/cl_dll/in_main.cpp#L1328) |
| `+jump` | Нажатие клавиши — прыжок | — | [К](../src_main/cl_dll/in_main.cpp#L1321) |
| `+klook` | Нажатие клавиши — управление взглядом клавишами движения | — | [К](../src_main/cl_dll/in_main.cpp#L1324) |
| `+left` | Нажатие клавиши — поворот влево | — | [К](../src_main/cl_dll/in_main.cpp#L1293) |
| `+lookdown` | Нажатие клавиши — взгляд вниз | — | [К](../src_main/cl_dll/in_main.cpp#L1303) |
| `+lookup` | Нажатие клавиши — взгляд вверх | — | [К](../src_main/cl_dll/in_main.cpp#L1301) |
| `+mlook` | Нажатие клавиши — управление взглядом мышью | — | [К](../src_main/cl_dll/in_main.cpp#L1326) |
| `+movedown` | Нажатие клавиши — движение вниз | — | [К](../src_main/cl_dll/in_main.cpp#L1291) |
| `+moveleft` | Нажатие клавиши — шаг влево | — | [К](../src_main/cl_dll/in_main.cpp#L1307) |
| `+moveright` | Нажатие клавиши — шаг вправо | — | [К](../src_main/cl_dll/in_main.cpp#L1309) |
| `+moveup` | Нажатие клавиши — движение вверх | — | [К](../src_main/cl_dll/in_main.cpp#L1289) |
| `+reload` | Нажатие клавиши — перезарядка оружия | — | [К](../src_main/cl_dll/in_main.cpp#L1332) |
| `+right` | Нажатие клавиши — поворот вправо | — | [К](../src_main/cl_dll/in_main.cpp#L1295) |
| `+score` | Нажатие клавиши — показ таблицы счёта | — | [К](../src_main/cl_dll/in_main.cpp#L1336) |
| `+showbudget` | Нажатие клавиши — показ панели затрат времени кадра | — | [К](../src_main/cl_dll/in_main.cpp#L1342) |
| `+showscores` | Нажатие клавиши — показ таблицы счёта | — | [К](../src_main/cl_dll/in_main.cpp#L1338) |
| `+showvprof` | Нажатие клавиши — показ панели профилировщика VProf | — | [К](../src_main/cl_dll/in_main.cpp#L1340) |
| `+speed` | Нажатие клавиши — ускорение или спринт в HL2 | — | [К](../src_main/cl_dll/in_main.cpp#L1311) |
| `+strafe` | Нажатие клавиши — боковое движение клавишами поворота | — | [К](../src_main/cl_dll/in_main.cpp#L1305) |
| `+use` | Нажатие клавиши — взаимодействие с объектом | — | [К](../src_main/cl_dll/in_main.cpp#L1319) |
| `+voicerecord` | Нажатие клавиши — передача голоса | — | [Д](../src_main/engine/host_cmd.cpp#L1614) |
| `+walk` | Нажатие клавиши — медленная ходьба | — | [К](../src_main/cl_dll/in_main.cpp#L1313) |
| `+zoom` | Нажатие клавиши — приближение вида | — | [К](../src_main/cl_dll/hl2_hud/c_basehlplayer.cpp#L50) |
| `-alt1` | Отпускание клавиши — дополнительное действие ALT1 | — | [К](../src_main/cl_dll/in_main.cpp#L1335) |
| `-attack` | Отпускание клавиши — основная атака | — | [К](../src_main/cl_dll/in_main.cpp#L1316) |
| `-attack2` | Отпускание клавиши — альтернативная атака | — | [К](../src_main/cl_dll/in_main.cpp#L1318) |
| `-back` | Отпускание клавиши — движение назад | — | [К](../src_main/cl_dll/in_main.cpp#L1300) |
| `-break` | Отпускание клавиши — отладочное прерывание при отпускании в Debug | — | [К](../src_main/cl_dll/in_main.cpp#L1347) |
| `-camdistance` | Отпускание клавиши — настройка расстояния до камеры мышью | — | [К](../src_main/cl_dll/in_camera.cpp#L669) |
| `-camin` | Отпускание клавиши — приближение камеры | — | [К](../src_main/cl_dll/in_camera.cpp#L660) |
| `-cammousemove` | Отпускание клавиши — управление камерой мышью | — | [К](../src_main/cl_dll/in_camera.cpp#L667) |
| `-camout` | Отпускание клавиши — отдаление камеры | — | [К](../src_main/cl_dll/in_camera.cpp#L662) |
| `-campitchdown` | Отпускание клавиши — наклон камеры вниз | — | [К](../src_main/cl_dll/in_camera.cpp#L654) |
| `-campitchup` | Отпускание клавиши — наклон камеры вверх | — | [К](../src_main/cl_dll/in_camera.cpp#L652) |
| `-camyawleft` | Отпускание клавиши — поворот камеры влево | — | [К](../src_main/cl_dll/in_camera.cpp#L656) |
| `-camyawright` | Отпускание клавиши — поворот камеры вправо | — | [К](../src_main/cl_dll/in_camera.cpp#L658) |
| `-commandermousemove` | Отпускание клавиши — перемещение мыши в режиме командира | — | [К](../src_main/cl_dll/in_main.cpp#L1288) |
| `-duck` | Отпускание клавиши — приседание | — | [К](../src_main/cl_dll/in_main.cpp#L1331) |
| `-forward` | Отпускание клавиши — движение вперёд | — | [К](../src_main/cl_dll/in_main.cpp#L1298) |
| `-graph` | Отпускание клавиши — показ сетевого графика | — | [К](../src_main/cl_dll/in_main.cpp#L1345) |
| `-jlook` | Отпускание клавиши — управление взглядом с джойстика | — | [К](../src_main/cl_dll/in_main.cpp#L1329) |
| `-jump` | Отпускание клавиши — прыжок | — | [К](../src_main/cl_dll/in_main.cpp#L1322) |
| `-klook` | Отпускание клавиши — управление взглядом клавишами движения | — | [К](../src_main/cl_dll/in_main.cpp#L1325) |
| `-left` | Отпускание клавиши — поворот влево | — | [К](../src_main/cl_dll/in_main.cpp#L1294) |
| `-lookdown` | Отпускание клавиши — взгляд вниз | — | [К](../src_main/cl_dll/in_main.cpp#L1304) |
| `-lookup` | Отпускание клавиши — взгляд вверх | — | [К](../src_main/cl_dll/in_main.cpp#L1302) |
| `-mlook` | Отпускание клавиши — управление взглядом мышью | — | [К](../src_main/cl_dll/in_main.cpp#L1327) |
| `-movedown` | Отпускание клавиши — движение вниз | — | [К](../src_main/cl_dll/in_main.cpp#L1292) |
| `-moveleft` | Отпускание клавиши — шаг влево | — | [К](../src_main/cl_dll/in_main.cpp#L1308) |
| `-moveright` | Отпускание клавиши — шаг вправо | — | [К](../src_main/cl_dll/in_main.cpp#L1310) |
| `-moveup` | Отпускание клавиши — движение вверх | — | [К](../src_main/cl_dll/in_main.cpp#L1290) |
| `-reload` | Отпускание клавиши — перезарядка оружия | — | [К](../src_main/cl_dll/in_main.cpp#L1333) |
| `-right` | Отпускание клавиши — поворот вправо | — | [К](../src_main/cl_dll/in_main.cpp#L1296) |
| `-score` | Отпускание клавиши — показ таблицы счёта | — | [К](../src_main/cl_dll/in_main.cpp#L1337) |
| `-showbudget` | Отпускание клавиши — показ панели затрат времени кадра | — | [К](../src_main/cl_dll/in_main.cpp#L1343) |
| `-showscores` | Отпускание клавиши — показ таблицы счёта | — | [К](../src_main/cl_dll/in_main.cpp#L1339) |
| `-showvprof` | Отпускание клавиши — показ панели профилировщика VProf | — | [К](../src_main/cl_dll/in_main.cpp#L1341) |
| `-speed` | Отпускание клавиши — ускорение или спринт в HL2 | — | [К](../src_main/cl_dll/in_main.cpp#L1312) |
| `-strafe` | Отпускание клавиши — боковое движение клавишами поворота | — | [К](../src_main/cl_dll/in_main.cpp#L1306) |
| `-use` | Отпускание клавиши — взаимодействие с объектом | — | [К](../src_main/cl_dll/in_main.cpp#L1320) |
| `-voicerecord` | Отпускание клавиши — передача голоса | — | [Д](../src_main/engine/host_cmd.cpp#L1615) |
| `-walk` | Отпускание клавиши — медленная ходьба | — | [К](../src_main/cl_dll/in_main.cpp#L1314) |
| `-zoom` | Отпускание клавиши — приближение вида | — | [К](../src_main/cl_dll/hl2_hud/c_basehlplayer.cpp#L65) |

[К указателю](#указатель)

## Команды A-B

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `_restart` | Перезапускает движок через лаунчер | — | [Д](../src_main/engine/host_cmd.cpp#L1606) |
| `_setrenderer` | Выбирает режим окна для перезапуска. Аргумент windowed включает окно | — | [Д](../src_main/engine/host_cmd.cpp#L1610) |
| `_setvideomode` | Сохраняет видеорежим по ширине, высоте и необязательной глубине цвета | — | [Д](../src_main/engine/host_cmd.cpp#L1609) |
| `addip` | Добавляет адрес в фильтр. Укажите число минут и IP, 0 минут означает бессрочно | — | [Д](../src_main/engine/sv_filter.cpp#L265) |
| `ai_clear_bad_links` | Снимает отметки непроходимости со связей навигационного графа | — | [С](../src_main/dlls/ai_concommands.cpp#L641) |
| `ai_debug_node_connect` | Показывает попытку соединить два узла навигации | — | [С](../src_main/dlls/ai_networkmanager.cpp#L44) |
| `ai_disable` | Переключает выполнение логики NPC. При отключении остаются анимации ожидания | C | [С](../src_main/dlls/ai_concommands.cpp#L38) |
| `ai_next_hull` | Перебирает габариты NPC для проверки проходимости | C | [С](../src_main/dlls/ai_concommands.cpp#L171) |
| `ai_nodes` | Переключает отображение узлов навигационной сети | C | [С](../src_main/dlls/ai_concommands.cpp#L186) |
| `ai_resume` | Возобновляет обычную работу NPC после ai_step | C | [С](../src_main/dlls/ai_concommands.cpp#L156) |
| `ai_show_connect` | Показывает доступные связи узлов для выбранных габаритов | C | [С](../src_main/dlls/ai_concommands.cpp#L84) |
| `ai_show_connect_fly` | Показывает воздушные связи навигационной сети | C | [С](../src_main/dlls/ai_concommands.cpp#L116) |
| `ai_show_connect_jump` | Показывает переходы между узлами прыжком | C | [С](../src_main/dlls/ai_concommands.cpp#L100) |
| `ai_show_graph_connect` | Показывает узлы, связанные с узлом под прицелом | C | [С](../src_main/dlls/ai_concommands.cpp#L238) |
| `ai_show_grid` | Рисует на полу сетку в направлении взгляда | C | [С](../src_main/dlls/ai_concommands.cpp#L131) |
| `ai_show_hints` | Показывает точки подсказок для ИИ и их доступность | C | [С](../src_main/dlls/ai_concommands.cpp#L53) |
| `ai_show_hull` | Отмечает габариты, для которых проходимы связи узлов | C | [С](../src_main/dlls/ai_concommands.cpp#L68) |
| `ai_show_visibility` | Отмечает узлы, видимые из выбранной точки | C | [С](../src_main/dlls/ai_concommands.cpp#L212) |
| `ai_step` | Останавливает NPC после текущей задачи. Повторный вызов выполняет следующую | C | [С](../src_main/dlls/ai_concommands.cpp#L144) |
| `ai_test_move_solver` | Проверяет расчёт движения NPC | Debug | [С](../src_main/dlls/ai_movesolver.cpp#L283) |
| `ainet_generate_report` | Выводит отчёт профилировщика навигационной сети | — | [С](../src_main/dlls/ai_concommands.cpp#L655) |
| `ainet_generate_report_only` | Выводит отчёт только по навигационной сети | — | [С](../src_main/dlls/ai_concommands.cpp#L660) |
| `air_density` | Меняет плотность воздуха для расчёта сопротивления | C | [С](../src_main/dlls/physics.cpp#L1772) |
| `alias` | Создаёт сокращение для строки команд или перечисляет сокращения | — | [Д](../src_main/engine/cmd.cpp#L610) |
| `autosave` | Запускает автоматическое сохранение | — | [Д](../src_main/engine/host_saverestore.cpp#L1908) |
| `begin` | Служебное завершение входа клиента в игру | — | [Д](../src_main/engine/host_cmd.cpp#L1639) |
| `benchframe` | Сохраняет кадр демозаписи и завершает игру. Аргументы — демо, номер кадра, файл TGA | — | [Д](../src_main/engine/cl_demo.cpp#L2818) |
| `bind` | Назначает клавише команду или показывает её текущую привязку | — | [Д](../src_main/engine/keys.cpp#L504) |
| `BindToggle` | Назначает клавише переключение переменной между 0 и 1 | — | [Д](../src_main/engine/cmd.cpp#L613) |
| `bloodspray` | Создаёт тестовые брызги крови | C | [С](../src_main/dlls/effects.cpp#L935) |
| `box` | Рисует отладочный параллелепипед по координатам двух углов | — | [Д](../src_main/engine/cl_main.cpp#L2247) |
| `buddha` | Позволяет получать урон без обычной смерти от потери здоровья | C | [С](../src_main/dlls/client.cpp#L400) |
| `bug` | Открывает или закрывает форму отчёта об ошибке | — | [Д](../src_main/engine/bugreporter.cpp#L1180) |
| `buildcubemaps` | Строит отражения для карты. Может перезаписать BSP, работайте с копией | — | [Д](../src_main/engine/gl_rmisc.cpp#L723) |

[К указателю](#указатель)

## Команды C-D

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `camortho` | Переключает камеру на ортографическую проекцию | C | [К](../src_main/cl_dll/in_camera.cpp#L665) |
| `cancelselect` | Закрывает меню выбора оружия | — | [К](../src_main/cl_dll/weapon_selection.cpp#L56) |
| `cd` | Управляет воспроизведением дорожек аудио-CD | — | [Д](../src_main/engine/cd.cpp#L43) |
| `centerview` | Постепенно возвращает взгляд к горизонту | — | [К](../src_main/cl_dll/view.cpp#L180) |
| `ch_createairboat` | Создаёт аэроглиссер перед игроком | C | [С](../src_main/dlls/player.cpp#L4865) |
| `ch_createjeep` | Создаёт джип перед игроком | C | [С](../src_main/dlls/player.cpp#L4833) |
| `changelevel` | Переводит сервер на указанную карту | — | [Д](../src_main/engine/host_cmd.cpp#L1629) |
| `changelevel2` | Продолжает игру на новой карте с переносом состояния через переход | — | [Д](../src_main/engine/host_cmd.cpp#L1630) |
| `cl_animationinfo` | Показывает сведения об анимации выбранного элемента HUD | — | [К](../src_main/cl_dll/hud_animationinfo.cpp#L339) |
| `cl_ent_absbox` | Показывает габариты объекта под прицелом в мировых координатах клиента | C | [К](../src_main/cl_dll/c_baseentity.cpp#L4299) |
| `cl_ent_bbox` | Показывает границы объекта под прицелом на клиенте | C | [К](../src_main/cl_dll/c_baseentity.cpp#L4289) |
| `cl_hud` | Показывает или скрывает HUD по аргументу on или off | — | [Д](../src_main/engine/cl_main.cpp#L2234) |
| `cl_panelanimation` | Перечисляет переменные анимации одной или всех панелей | — | [К](../src_main/cl_dll/vgui_int.cpp#L207) |
| `cl_precacheinfo` | Выводит сведения о предварительной загрузке на клиенте | — | [Д](../src_main/engine/cl_main.cpp#L2860) |
| `cl_removedecals` | Снимает декали с объекта под прицелом | C | [К](../src_main/cl_dll/c_baseentity.cpp#L4242) |
| `cl_showents` | Перечисляет клиентские сущности | — | [Д](../src_main/engine/cl_main.cpp#L2233) |
| `cl_sizeof` | Выводит размер указанного клиентского класса | — | [К](../src_main/cl_dll/c_baseentity.cpp#L3652) |
| `cl_soundemitter_flush` | Обновляет клиентские определения звуков | — | [К](../src_main/game_shared/SoundEmitterSystem.cpp#L343) |
| `cl_view` | Переключает точку обзора на сущность с указанным индексом | — | [Д](../src_main/engine/cl_main.cpp#L2243) |
| `clear` | Очищает видимое содержимое консоли | — | [Д](../src_main/engine/console.cpp#L947) |
| `cmd` | Передаёт следующую команду серверу | — | [Д](../src_main/engine/cmd.cpp#L611) |
| `collision_test` | Запускает проверку системы столкновений | C | [С](../src_main/dlls/physgun.cpp#L1504) |
| `connect` | Подключается к серверу по адресу с необязательным портом | — | [Д](../src_main/engine/cl_main.cpp#L2236) |
| `CreateHairball` | Создаёт клиентский тестовый клубок волос | C | [К](../src_main/cl_dll/c_hairball.cpp#L342) |
| `creditsdone` | Сообщает об окончании титров | — | [С](../src_main/dlls/EnvMessage.cpp#L219) |
| `cvarlist` | Перечисляет переменные. Принимает префикс или log и имя файла | — | [Д](../src_main/engine/cvar.cpp#L996) |
| `demomap` | Загружает карту и начинает запись демо. Укажите карту и имя записи | — | [Д](../src_main/engine/host_listmaps.cpp#L624) |
| `demopause` | Приостанавливает воспроизведение демо | — | [Д](../src_main/engine/cl_demo.cpp#L2825) |
| `demopauseafterinit` | Ставит демо на паузу после инициализации | — | [Д](../src_main/engine/cl_demo.cpp#L2856) |
| `demoresume` | Продолжает воспроизведение демо | — | [Д](../src_main/engine/cl_demo.cpp#L2833) |
| `demos` | Возвращается к циклу воспроизведения демо | — | [Д](../src_main/engine/host_cmd.cpp#L1619) |
| `demoskip` | Переходит к заданному кадру демо с возможностью остановки на нём | — | [Д](../src_main/engine/cl_demo.cpp#L2823) |
| `demotogglepause` | Переключает паузу демо | — | [Д](../src_main/engine/cl_demo.cpp#L2841) |
| `differences` | Показывает переменные, отличающиеся от исходных значений | — | [Д](../src_main/engine/cvar.cpp#L1000) |
| `disconnect` | Отключает от текущей игровой сессии | — | [Д](../src_main/engine/host_cmd.cpp#L1627) |
| `drawcross` | Рисует крест в точке x y z | C | [С](../src_main/dlls/client.cpp#L348) |
| `drawline` | Рисует отрезок по двум тройкам координат. Красный указывает на столкновение | C | [С](../src_main/dlls/client.cpp#L313) |
| `dropclient` | Служебное отключение клиента от сервера | — | [Д](../src_main/engine/sv_user.cpp#L554) |
| `dropprimary` | Запрашивает сброс основного оружия. Зависит от режима оружия в HL2 | — | [К](../src_main/cl_dll/hl2_hud/c_basehlplayer.cpp#L31) |
| `dti_flush` | Записывает статистику сетевых таблиц при запуске с -dti | — | [Д](../src_main/engine/host.cpp#L552) |
| `dump_globals` | Выводит глобальные состояния сущностей | — | [С](../src_main/dlls/globalstate.cpp#L140) |
| `dumpeventqueue` | Показывает ожидающие события входов и выходов сущностей | C | [С](../src_main/dlls/cbase.cpp#L620) |
| `dumpstringtables` | Выводит содержимое сетевых таблиц строк | — | [Д](../src_main/engine/host_cmd.cpp#L1600) |

[К указателю](#указатель)

## Команды E-H

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `echo` | Печатает переданный текст в консоли | — | [Д](../src_main/engine/cmd.cpp#L609) |
| `endmovie` | Завершает захват кадров | — | [Д](../src_main/engine/cl_main.cpp#L2241) |
| `ent_absbox` | Показывает мировые границы выбранных сущностей | C | [С](../src_main/dlls/baseentity.cpp#L3707) |
| `ent_bbox` | Показывает границы, используемые сущностями при движении | C | [С](../src_main/dlls/baseentity.cpp#L3699) |
| `ent_dump` | Выводит данные сущности по имени | C | [С](../src_main/dlls/baseentity.cpp#L3910) |
| `ent_fire` | Отправляет сущности вход. Порядок аргументов — цель, действие, значение, задержка | C | [С](../src_main/dlls/baseentity.cpp#L3965) |
| `ent_info` | Показывает сведения о классе сущностей | C | [С](../src_main/dlls/baseentity.cpp#L4024) |
| `ent_messages` | Переключает отображение входящих и исходящих событий сущности | C | [С](../src_main/dlls/baseentity.cpp#L4036) |
| `ent_name` | Переключает отображение имён сущностей | C | [С](../src_main/dlls/baseentity.cpp#L3685) |
| `ent_pause` | Приостанавливает или продолжает обработку событий сущностей | C | [С](../src_main/dlls/baseentity.cpp#L4055) |
| `ent_pivot` | Показывает точку привязки и оси сущности | C | [С](../src_main/dlls/baseentity.cpp#L4082) |
| `ent_rbox` | Показывает отладочные границы выбранных сущностей | C | [С](../src_main/dlls/baseentity.cpp#L3714) |
| `ent_remove` | Удаляет объект по имени, классу или под прицелом | C | [С](../src_main/dlls/baseentity.cpp#L3749) |
| `ent_remove_all` | Удаляет все сущности с указанным именем или классом | C | [С](../src_main/dlls/baseentity.cpp#L3785) |
| `ent_setname` | Задаёт targetname. Сначала укажите новое имя, затем цель | C | [С](../src_main/dlls/baseentity.cpp#L3831) |
| `ent_step` | Обрабатывает одно событие при активной ent_pause | C | [С](../src_main/dlls/baseentity.cpp#L4098) |
| `ent_text` | Показывает отладочный текст над сущностью | C | [С](../src_main/dlls/baseentity.cpp#L3692) |
| `envmap` | Снимает окружение для текстуры отражений | — | [Д](../src_main/engine/gl_rmisc.cpp#L722) |
| `escape` | Обрабатывает нажатие Escape | — | [Д](../src_main/engine/keys.cpp#L507) |
| `exec` | Выполняет файл команд из cfg, расширение .cfg можно опустить | — | [Д](../src_main/engine/cmd.cpp#L606) |
| `exit` | Завершает игру, как quit | — | [Д](../src_main/engine/host_cmd.cpp#L1604) |
| `fadein` | Плавно возвращает изображение из затемнения. Можно указать время и RGB | — | [С](../src_main/dlls/EnvFade.cpp#L165) |
| `fadeout` | Плавно закрывает изображение заданным цветом. Можно указать время и RGB | — | [С](../src_main/dlls/EnvFade.cpp#L149) |
| `find` | Ищет фрагмент в именах и справке команд и переменных | — | [Д](../src_main/engine/cvar.cpp#L998) |
| `firetarget` | Активирует объекты по имени или классу, без аргумента — объект под прицелом | C | [С](../src_main/dlls/baseentity.cpp#L3922) |
| `firstperson` | Включает вид от первого лица | — | [К](../src_main/cl_dll/in_camera.cpp#L664) |
| `flush` | Очищает кэш памяти | — | [Д](../src_main/engine/zone.cpp#L733) |
| `force_centerview` | Сразу выравнивает взгляд по вертикали | — | [К](../src_main/cl_dll/in_main.cpp#L1348) |
| `fov` | Меняет угол обзора игрока | — | [С](../src_main/dlls/client.cpp#L510) |
| `fs_warning_level` | Задаёт уровень предупреждений файловой системы | — | [Д](../src_main/engine/filesystem_engine.cpp#L82) |
| `fullinfo` | Передаёт полную строку информации об игроке | — | [Д](../src_main/engine/host_cmd.cpp#L1644) |
| `give` | Выдаёт игроку предмет по имени класса, например weapon_crowbar | C | [С](../src_main/dlls/client.cpp#L448) |
| `god` | Переключает неуязвимость. Обработчик дополнительно проверяет sv_cheats | C | [С](../src_main/dlls/client.cpp#L784) |
| `heartbeat` | Запрашивает отправку сигнала присутствия мастер-серверам | — | [Д](../src_main/engine/sv_master.cpp#L629) |
| `help` | Показывает справку для указанной команды или переменной | — | [Д](../src_main/engine/cvar.cpp#L997) |
| `hideconsole` | Закрывает консоль | — | [Д](../src_main/engine/console.cpp#L946) |
| `host_writeconfig` | Сохраняет настройки и привязки в `cfg/config.cfg`. С аргументом `имя` записывает `cfg/имя.cfg`. Пропускает файлы только для чтения | — | [Д](../src_main/engine/host.cpp#L699) |
| `hurtme` | Наносит игроку указанное количество урона | C | [С](../src_main/dlls/client.cpp#L901) |

[К указателю](#указатель)

## Команды I-L

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `impulse` | Передаёт числовой код действия с очередной командой игрока | — | [К](../src_main/cl_dll/in_main.cpp#L1323) |
| `incrementvar` | Изменяет переменную циклически. Укажите имя, минимум, максимум и шаг | — | [Д](../src_main/engine/host_cmd.cpp#L1650) |
| `info` | Выводит пользовательскую информацию игрока по userid | — | [Д](../src_main/engine/sv_user.cpp#L555) |
| `invnext` | Выбирает следующее оружие в инвентаре | — | [К](../src_main/cl_dll/weapon_selection.cpp#L57) |
| `invprev` | Выбирает предыдущее оружие в инвентаре | — | [К](../src_main/cl_dll/weapon_selection.cpp#L58) |
| `joyadvancedupdate` | Перечитывает назначения осей джойстика | — | [К](../src_main/cl_dll/in_main.cpp#L1349) |
| `key_findbinding` | Ищет клавишу, назначенную указанной команде | — | [Д](../src_main/engine/keys.cpp#L509) |
| `key_listboundkeys` | Перечисляет клавиши с назначенными командами | — | [Д](../src_main/engine/keys.cpp#L508) |
| `kick` | Отключает выбранного игрока от сервера | — | [Д](../src_main/engine/host_cmd.cpp#L1641) |
| `kill` | Убивает персонажа игрока | — | [С](../src_main/dlls/client.cpp#L379) |
| `killserver` | Останавливает локальный сервер | — | [Д](../src_main/engine/host_cmd.cpp#L1601) |
| `lastinv` | Возвращает последнее использованное оружие | — | [К](../src_main/cl_dll/weapon_selection.cpp#L59) |
| `light_crosshair` | Выводит RGB карты освещения под прицелом | — | [Д](../src_main/engine/host_cmd.cpp#L149) |
| `linefile` | Загружает диагностическую линию утечки карты | — | [Д](../src_main/engine/gl_rmisc.cpp#L725) |
| `list` | Выводит сохранённый список найденных серверов | — | [Д](../src_main/engine/cl_main.cpp#L2246) |
| `listdemo` | Показывает содержимое файла демо | — | [Д](../src_main/engine/cl_demo.cpp#L2817) |
| `listip` | Перечисляет IP-адреса в фильтре сервера | — | [Д](../src_main/engine/sv_filter.cpp#L267) |
| `load` | Загружает сохранение по имени | — | [Д](../src_main/engine/host_saverestore.cpp#L1905) |
| `log_addaddress` | Добавляет адрес и порт получателя удалённых журналов | — | [Д](../src_main/engine/sv_log.cpp#L57) |
| `log_console` | Переключает вывод событий журнала в консоль | — | [Д](../src_main/engine/sv_log.cpp#L41) |
| `log_events` | Управляет журналированием событий сервера | — | [Д](../src_main/engine/sv_log.cpp#L52) |
| `log_file` | Включает или отключает запись журнала в файл | — | [Д](../src_main/engine/sv_log.cpp#L30) |
| `log_level` | Устанавливает уровень журналирования от 0 до 15 | — | [Д](../src_main/engine/sv_log.cpp#L87) |
| `log_udp` | Переключает отправку журнала по UDP получателям из списка | — | [Д](../src_main/engine/sv_log.cpp#L98) |

[К указателю](#указатель)

## Команды M

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `map` | Запускает карту по имени без расширения .bsp | — | [Д](../src_main/engine/host_listmaps.cpp#L629) |
| `map_background` | Загружает карту в качестве фона меню | — | [Д](../src_main/engine/host_listmaps.cpp#L630) |
| `map_edit` | Открывает карту для совместной работы с редактором | — | [Д](../src_main/engine/host_cmd.cpp#L1611) |
| `maps` | Выводит список карт по фильтру, например maps * | — | [Д](../src_main/engine/host_listmaps.cpp#L628) |
| `mat_crosshair` | Печатает имя материала под прицелом | — | [Д](../src_main/engine/gl_matsysiface.cpp#L110) |
| `mat_debug` | Переключает отладку материала по имени | — | [Д](../src_main/engine/gl_matsysiface.cpp#L109) |
| `mat_info` | Выводит сведения о системе материалов и графическом оборудовании | — | [Д](../src_main/engine/gl_matsysiface.cpp#L107) |
| `mat_reloadallmaterials` | Перезагружает все материалы | — | [Д](../src_main/engine/host_cmd.cpp#L1646) |
| `mat_reloadmaterial` | Перезагружает указанный материал | — | [Д](../src_main/engine/host_cmd.cpp#L1645) |
| `mat_reloadtextures` | Перезагружает текстуры | — | [Д](../src_main/engine/host_cmd.cpp#L1647) |
| `mat_showmaterials` | Перечисляет материалы | — | [Д](../src_main/engine/host_cmd.cpp#L1621) |
| `mat_showmaterialsverbose` | Выводит подробный список материалов | — | [Д](../src_main/engine/host_cmd.cpp#L1622) |
| `mat_showtextures` | Перечисляет текстуры | — | [Д](../src_main/engine/host_cmd.cpp#L1623) |
| `mat_suppress` | Переключает подавление отрисовки указанного материала | — | [Д](../src_main/engine/gl_matsysiface.cpp#L108) |
| `maxplayers` | Меняет лимит игроков до запуска сервера | — | [Д](../src_main/engine/sv_main.cpp#L4720) |
| `mcache` | Показывает содержимое кэша моделей | — | [Д](../src_main/engine/host_cmd.cpp#L1648) |
| `mdl44_animation_check` | Проверяет описания и блоки анимаций MDL 44 | — | [Д](../src_main/engine/mdl44_check.cpp#L2975) |
| `mdl44_autoplay_cache_test` | Сверяет кэшированные изменения автоматических анимаций с полным расчётом | — | [Д](../src_main/engine/mdl44_check.cpp#L2354) |
| `mdl44_autoplay_locks_test` | Проверяет фиксацию стоп при автоматической анимации | — | [Д](../src_main/engine/mdl44_check.cpp#L2408) |
| `mdl44_binding_check` | Проверяет скелет и веса костей для вершин VVD | — | [Д](../src_main/engine/mdl44_check.cpp#L2957) |
| `mdl44_bone_check` | Показывает кость в системе координат модели | — | [Д](../src_main/engine/mdl44_check.cpp#L464) |
| `mdl44_cache_check` | Показывает кэшированные метаданные MDL 44 | — | [Д](../src_main/engine/mdl44_check.cpp#L367) |
| `mdl44_cache_test` | Проверяет освобождение и повторное создание кэша статической модели на GPU | — | [Д](../src_main/engine/mdl44_check.cpp#L3200) |
| `mdl44_check` | Проверяет статическую модель и связанные файлы VVD и VTX | — | [Д](../src_main/engine/mdl44_check.cpp#L3086) |
| `mdl44_client_hitbox_pose_test` | Проверяет трассировку хитбоксов гражданина в мировых координатах | Debug | [К](../src_main/cl_dll/c_baseanimating.cpp#L2828) |
| `mdl44_collision_reload_test` | Проверяет повторную загрузку PHY после удаления метаданных из кэша | — | [Д](../src_main/engine/mdl44_check.cpp#L2833) |
| `mdl44_geometry_cache_test` | Проверяет совместное использование геометрии модели | — | [Д](../src_main/engine/mdl44_check.cpp#L523) |
| `mdl44_gpu_reload_test` | Проверяет замену сетки StudioRender после ошибки данных модели | — | [Д](../src_main/engine/mdl44_check.cpp#L3153) |
| `mdl44_ik_check` | Показывает правила обратной кинематики группы анимаций | — | [Д](../src_main/engine/mdl44_check.cpp#L394) |
| `mdl44_ik_ground_check` | Проверяет поиск поверхности и постановку ног без изменения модели | — | [Д](../src_main/engine/mdl44_check.cpp#L1320) |
| `mdl44_ik_solve_check` | Проверяет решение цепочки обратной кинематики для смещённой цели | — | [Д](../src_main/engine/mdl44_check.cpp#L1289) |
| `mdl44_ik_targets_check` | Показывает смешанные цели обратной кинематики анимации | — | [Д](../src_main/engine/mdl44_check.cpp#L444) |
| `mdl44_included_ani_test` | Проверяет общие данные ANI у двух моделей | — | [Д](../src_main/engine/mdl44_check.cpp#L757) |
| `mdl44_included_cache_test` | Проверяет совместное использование подключённых MDL двумя моделями | — | [Д](../src_main/engine/mdl44_check.cpp#L70) |
| `mdl44_metadata_cache_test` | Проверяет сброс и повторную загрузку метаданных | — | [Д](../src_main/engine/mdl44_check.cpp#L2600) |
| `mdl44_missing_include_test` | Проверяет поведение при отсутствии подключённой модели | — | [Д](../src_main/engine/mdl44_check.cpp#L1989) |
| `mdl44_model_restore_test` | Проверяет восстановление модели после вытеснения из кэша | — | [Д](../src_main/engine/mdl44_check.cpp#L2861) |
| `mdl44_native_queries_test` | Сравнивает запросы анимаций, костей и точек крепления с метаданными | — | [Д](../src_main/engine/mdl44_check.cpp#L2020) |
| `mdl44_pose_benchmark` | Измеряет скорость расчёта позы с кэшем при включённых и выключенных автоанимациях | — | [Д](../src_main/engine/mdl44_check.cpp#L2495) |
| `mdl44_pose_cache_test` | Сверяет результат кэширования поз с полным пересчётом | — | [Д](../src_main/engine/mdl44_check.cpp#L2454) |
| `mdl44_pose_check` | Вычисляет позу и деформирует вершины на CPU | — | [Д](../src_main/engine/mdl44_check.cpp#L2998) |
| `mdl44_rigid_bounds_check` | Показывает границы жёсткой модели по заголовку MDL | — | [Д](../src_main/engine/mdl44_check.cpp#L1926) |
| `mdl44_rigid_cache_test` | Проверяет владение кэшем жёстких моделей и его перезагрузку | — | [Д](../src_main/engine/mdl44_check.cpp#L2886) |
| `mdl44_shared_gpu_test` | Проверяет повторное использование статических данных модели на GPU | — | [Д](../src_main/engine/mdl44_check.cpp#L1856) |
| `mdl44_skeleton_check` | Проверяет скелет модели MDL 44 | — | [Д](../src_main/engine/mdl44_check.cpp#L2942) |
| `mdl44_skin_draw_test` | Загружает и отрисовывает контрольную позу со скиннингом | — | [Д](../src_main/engine/mdl44_check.cpp#L3037) |
| `mdl44_transition_layers_test` | Проверяет общий лимит слоёв переходов и наложений | — | [Д](../src_main/engine/mdl44_check.cpp#L2648) |
| `mdl44_transition_time_test` | Проверяет время смешивания и переходы между анимациями | — | [Д](../src_main/engine/mdl44_check.cpp#L2690) |
| `mdl44_upload` | Проверяет создание и освобождение статических сеток на GPU | — | [Д](../src_main/engine/mdl44_check.cpp#L3124) |
| `mdl44_virtual_check` | Показывает подключённые модели и виртуальные последовательности анимации | — | [Д](../src_main/engine/mdl44_check.cpp#L497) |
| `mem_dump` | Запрашивает статистику распределителя памяти | — | [Д](../src_main/engine/cmd.cpp#L614) |
| `memall` | Выводит сводные сведения о памяти | Debug | [Д](../src_main/engine/zone.cpp#L1039) |
| `memcache` | Выводит статистику кэша памяти | Debug | [Д](../src_main/engine/zone.cpp#L1036) |
| `memhunk` | Выводит статистику основного блока памяти движка | Debug | [Д](../src_main/engine/zone.cpp#L1035) |
| `memmodels` | Показывает расход памяти на кэш моделей | Debug | [Д](../src_main/engine/zone.cpp#L1041) |
| `memprint` | Выводит содержимое памяти движка | Debug | [Д](../src_main/engine/zone.cpp#L1037) |
| `memprintall` | Печатает подробный список всех выделений памяти движка | Debug | [Д](../src_main/engine/zone.cpp#L1038) |
| `memsound` | Показывает расход памяти на кэш звуков | Debug | [Д](../src_main/engine/zone.cpp#L1040) |

[К указателю](#указатель)

## Команды N-Q

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `new` | Начинает служебный обмен данными при подключении клиента | — | [Д](../src_main/engine/host_cmd.cpp#L1649) |
| `nextdemo` | Переходит к следующей записи в цикле демо | — | [Д](../src_main/engine/host_cmd.cpp#L1618) |
| `noclip` | Переключает свободный полёт сквозь объекты. Проверяет sv_cheats | C | [С](../src_main/dlls/client.cpp#L758) |
| `notarget` | Переключает игнорирование игрока NPC. Проверяет sv_cheats | C | [С](../src_main/dlls/client.cpp#L877) |
| `npc_bipass` | Рисует попытки локального обхода препятствий NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L247) |
| `npc_combat` | Показывает сведения об отряде и противнике NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L567) |
| `npc_conditions` | Выводит текущие условия ИИ персонажа | C | [С](../src_main/dlls/ai_concommands.cpp#L598) |
| `npc_create` | Создаёт NPC указанного класса в точке прицеливания | C | [С](../src_main/dlls/ai_concommands.cpp#L350) |
| `npc_create_aimed` | Создаёт NPC в точке прицеливания лицом от игрока | C | [С](../src_main/dlls/ai_concommands.cpp#L418) |
| `npc_destroy` | Удаляет NPC по имени, классу или под прицелом | C | [С](../src_main/dlls/ai_concommands.cpp#L256) |
| `npc_destroy_unselected` | Удаляет всех невыбранных NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L436) |
| `npc_enemies` | Показывает запомненные NPC позиции врагов | C | [С](../src_main/dlls/ai_concommands.cpp#L275) |
| `npc_focus` | Показывает линии к противнику и цели NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L284) |
| `npc_freeze` | Останавливает или освобождает выбранных NPC либо NPC под прицелом | C | [С](../src_main/dlls/ai_concommands.cpp#L486) |
| `npc_go` | Отправляет выбранных NPC к точке прицеливания | C | [С](../src_main/dlls/ai_concommands.cpp#L511) |
| `npc_go_random` | Отправляет выбранных NPC к случайному узлу | C | [С](../src_main/dlls/ai_concommands.cpp#L521) |
| `npc_kill` | Убивает NPC по имени, классу или под прицелом | C | [С](../src_main/dlls/ai_concommands.cpp#L265) |
| `npc_nearest` | Отмечает ближайший к NPC узел навигации | C | [С](../src_main/dlls/ai_concommands.cpp#L540) |
| `npc_reset` | Перезагружает сценарии поведения всех NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L531) |
| `npc_route` | Рисует маршрут и путевые точки NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L549) |
| `npc_select` | Добавляет NPC в выборку или исключает из неё | C | [С](../src_main/dlls/ai_concommands.cpp#L558) |
| `npc_squads` | Устаревший просмотр отрядов. Используйте npc_combat | C | [С](../src_main/dlls/ai_concommands.cpp#L569) |
| `npc_steering` | Показывает препятствия, которые обходит NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L618) |
| `npc_steering_all` | Показывает препятствия для всех NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L637) |
| `npc_task_text` | Печатает задачи и условия прерывания поведения в консоли | C | [С](../src_main/dlls/ai_concommands.cpp#L588) |
| `npc_tasks` | Показывает задачи выбранного NPC в игровом мире | C | [С](../src_main/dlls/ai_concommands.cpp#L579) |
| `npc_viewcone` | Рисует сектор обзора NPC | C | [С](../src_main/dlls/ai_concommands.cpp#L608) |
| `path` | Показывает пути поиска файлов | — | [Д](../src_main/engine/filesystem_engine.cpp#L26) |
| `pause` | Переключает паузу игры | — | [Д](../src_main/engine/host_cmd.cpp#L1637) |
| `phys_swap` | Переключает гравипушку и последнее оружие | — | [С](../src_main/dlls/client.cpp#L647) |
| `physics_highlight_active` | Показывает границы всех активных физических объектов | — | [С](../src_main/dlls/physics.cpp#L1009) |
| `physics_report_active` | Перечисляет активные физические объекты | — | [С](../src_main/dlls/physics.cpp#L1014) |
| `picker` | Показывает границы, оси и отладочную информацию объекта под прицелом | C | [С](../src_main/dlls/baseentity.cpp#L4071) |
| `ping` | Показывает задержки игроков | — | [Д](../src_main/engine/host_cmd.cpp#L1642) |
| `pingservers` | Ищет серверы широковещательным запросом в локальной сети | — | [Д](../src_main/engine/cl_main.cpp#L2244) |
| `play` | Воспроизводит указанный звук | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L232) |
| `playdemo` | Воспроизводит демозапись по имени | — | [Д](../src_main/engine/cl_demo.cpp#L2814) |
| `playflush` | Вызывает тот же обработчик воспроизведения, что и play | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L233) |
| `playvol` | Воспроизводит звук с заданной громкостью | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L234) |
| `prespawn` | Запрашивает начальные данные сервера до появления игрока | — | [Д](../src_main/engine/host_cmd.cpp#L1640) |
| `prop_crosshair` | Выводит сведения о статической модели под прицелом | — | [Д](../src_main/engine/staticpropmgr.cpp#L1665) |
| `prop_debug` | Раскрашивает границы физических объектов по режиму их обработки | C | [С](../src_main/dlls/props.cpp#L475) |
| `quit` | Завершает игру | — | [Д](../src_main/engine/host_cmd.cpp#L1603) |
| `quti` | Альтернативное написание quit, также завершает игру | — | [Д](../src_main/engine/host_cmd.cpp#L1605) |

[К указателю](#указатель)

## Команды R-S

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `r_3dnow` | Разрешает или запрещает инструкции 3DNow! в математической библиотеке | — | [Д](../src_main/engine/initmathlib.cpp#L108) |
| `r_cheapwaterend` | Задаёт дистанцию полного перехода к упрощённой воде | — | [К](../src_main/cl_dll/view_scene.cpp#L2677) |
| `r_cheapwaterstart` | Задаёт дистанцию начала перехода к упрощённой воде | — | [К](../src_main/cl_dll/view_scene.cpp#L2676) |
| `r_mmx` | Управляет использованием MMX в математической библиотеке | — | [Д](../src_main/engine/initmathlib.cpp#L105) |
| `r_screenoverlay` | Устанавливает материал полноэкранного наложения | — | [К](../src_main/cl_dll/view_scene.cpp#L2678) |
| `r_shadowangles` | Задаёт направление проекции теней тремя углами | — | [К](../src_main/cl_dll/clientshadowmgr.cpp#L813) |
| `r_shadowblobbycutoff` | Задаёт порог площади для перехода к упрощённой тени | — | [К](../src_main/cl_dll/clientshadowmgr.cpp#L816) |
| `r_shadowbreak` | Запрашивает остановку отладчика при обработке теней | Debug | [К](../src_main/cl_dll/clientshadowmgr.cpp#L1722) |
| `r_shadowcolor` | Задаёт цвет теней по компонентам RGB | — | [К](../src_main/cl_dll/clientshadowmgr.cpp#L814) |
| `r_shadowdir` | Задаёт вектор направления теней по x y z | — | [К](../src_main/cl_dll/clientshadowmgr.cpp#L812) |
| `r_shadowdist` | Задаёт дальность проекции теней | — | [К](../src_main/cl_dll/clientshadowmgr.cpp#L815) |
| `r_sse` | Управляет использованием SSE в математической библиотеке | — | [Д](../src_main/engine/initmathlib.cpp#L106) |
| `r_sse2` | Управляет использованием SSE2 в математической библиотеке | — | [Д](../src_main/engine/initmathlib.cpp#L107) |
| `rcon` | Передаёт команду администрирования удалённому серверу | — | [Д](../src_main/engine/cl_main.cpp#L2242) |
| `recompute_speed` | Повторно измеряет тактовую частоту процессора | — | [Д](../src_main/engine/host.cpp#L543) |
| `reconnect` | Запускает повторное подключение в текущей сессии | — | [Д](../src_main/engine/cl_main.cpp#L2237) |
| `record` | Начинает запись демо с указанным именем | — | [Д](../src_main/engine/cl_demo.cpp#L2820) |
| `reload` | Загружает последнее сохранение или перезапускает уровень | — | [Д](../src_main/engine/host_cmd.cpp#L1628) |
| `removeip` | Удаляет адрес из IP-фильтра | — | [Д](../src_main/engine/sv_filter.cpp#L266) |
| `restart` | Начинает текущую карту заново | — | [Д](../src_main/engine/host_cmd.cpp#L1626) |
| `retry` | Повторяет попытку подключения к последнему серверу | — | [Д](../src_main/engine/cl_main.cpp#L2235) |
| `revert` | Восстанавливает исходное значение переменной. Аргумент all сбрасывает все | — | [Д](../src_main/engine/cvar.cpp#L999) |
| `save` | Сохраняет игру под указанным именем | — | [Д](../src_main/engine/host_saverestore.cpp#L1907) |
| `say` | Отправляет сообщение в общий чат | — | [С](../src_main/dlls/client.cpp#L412), [Д](../src_main/engine/host_cmd.cpp#L1632) |
| `say_team` | Отправляет сообщение команде игрока | — | [С](../src_main/dlls/client.cpp#L424), [Д](../src_main/engine/host_cmd.cpp#L1633) |
| `screenshot` | Снимает текущий кадр | — | [Д](../src_main/engine/cl_main.cpp#L2239) |
| `setang` | Задаёт наклон и поворот взгляда, при необходимости крен. Проверяет sv_cheats | C | [С](../src_main/dlls/client.cpp#L852) |
| `setinfo` | Меняет поле пользовательской информации по ключу и значению | — | [Д](../src_main/engine/host_cmd.cpp#L1643) |
| `setmaster` | Настраивает список мастер-серверов | — | [Д](../src_main/engine/sv_master.cpp#L628) |
| `setmodel` | Меняет модель игрока | — | [С](../src_main/dlls/client.cpp#L529) |
| `setoverview` | Настраивает параметры обзорной карты | — | [К](../src_main/cl_dll/view.cpp#L86) |
| `setpause` | Ставит игру на паузу | — | [Д](../src_main/engine/host_cmd.cpp#L1635) |
| `setpos` | Перемещает игрока в координаты x y z. Проверяет sv_cheats | C | [С](../src_main/dlls/client.cpp#L821) |
| `shake` | Создаёт тряску экрана вокруг игрока | — | [С](../src_main/dlls/EnvShake.cpp#L328) |
| `slist` | Запрашивает список доступных серверов | — | [Д](../src_main/engine/cl_main.cpp#L2245) |
| `slot0` | Выбирает слот оружия по клавише 0 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L55) |
| `slot1` | Выбирает слот оружия по клавише 1 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L46) |
| `slot2` | Выбирает слот оружия по клавише 2 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L47) |
| `slot3` | Выбирает слот оружия по клавише 3 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L48) |
| `slot4` | Выбирает слот оружия по клавише 4 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L49) |
| `slot5` | Выбирает слот оружия по клавише 5 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L50) |
| `slot6` | Выбирает слот оружия по клавише 6 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L51) |
| `slot7` | Выбирает слот оружия по клавише 7 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L52) |
| `slot8` | Выбирает слот оружия по клавише 8 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L53) |
| `slot9` | Выбирает слот оружия по клавише 9 | — | [К](../src_main/cl_dll/weapon_selection.cpp#L54) |
| `snapshot` | Снимает кадр тем же обработчиком, что и screenshot | — | [Д](../src_main/engine/cl_main.cpp#L2238) |
| `snapto` | Переключает мгновенное перемещение камеры к заданным углам | — | [К](../src_main/cl_dll/in_camera.cpp#L670) |
| `sndplaydelay` | Воспроизводит звук с задержкой в мс. Отрицательная задержка пропускает начало | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L2723) |
| `soundfade` | Временно приглушает звук. Задайте процент, время удержания и при необходимости длительности переходов | — | [Д](../src_main/engine/host_cmd.cpp#L1612) |
| `soundinfo` | Выводит сведения о звуковом устройстве | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L238) |
| `soundlist` | Перечисляет загруженные звуки | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L237) |
| `soundscape_flush` | Обновляет определения звуковых окружений на клиенте | — | [К](../src_main/cl_dll/c_soundscape.cpp#L260) |
| `spawn` | Служебный запрос появления клиента на сервере | — | [Д](../src_main/engine/host_cmd.cpp#L1638) |
| `speak` | Воспроизводит звуковую фразу | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L235) |
| `spike` | Имитирует резкий скачок времени кадра для профилирования | — | [Д](../src_main/engine/vprof_engine.cpp#L77) |
| `startdemos` | Задаёт последовательность демозаписей для воспроизведения | — | [Д](../src_main/engine/host_cmd.cpp#L1617) |
| `startmovie` | Начинает покадровую запись с заданным именем | — | [Д](../src_main/engine/cl_main.cpp#L2240) |
| `startupmenu` | Загружает фон меню. `force` принудительно возвращает в меню, `playendgamevid` и `playrecapvid` перезапускают игру с соответствующим списком роликов | — | [Д](../src_main/engine/cl_main.cpp#L2442) |
| `status` | Печатает состояние сервера, карту и список игроков | — | [Д](../src_main/engine/host_cmd.cpp#L1602) |
| `stop` | Завершает запись демо | — | [Д](../src_main/engine/cl_demo.cpp#L2821) |
| `stopdemo` | Прерывает воспроизведение демо | — | [Д](../src_main/engine/host_cmd.cpp#L1620) |
| `stopsound` | Останавливает воспроизводимые звуки | C | [Д](../src_main/engine/audio/private/snd_dma.cpp#L236) |
| `studio_collision_info_test` | Сверяет свойства столкновений с данными модели | — | [Д](../src_main/engine/mdl44_check.cpp#L2814) |
| `studio_follow_bones_test` | Проверяет объединение костей и точки крепления на модели гражданина | Debug | [К](../src_main/cl_dll/c_baseanimating.cpp#L2705) |
| `studio_framebuffer_material_test` | Проверяет использование буфера кадра материалами модели | — | [Д](../src_main/engine/mdl44_check.cpp#L2576) |
| `studio_header_interface_test` | Проверяет запросы заголовка модели и совместимость интерфейсов | — | [Д](../src_main/engine/mdl44_check.cpp#L2520) |
| `studio_keyvalues_test` | Сверяет KeyValues модели с закреплённым заголовком | — | [Д](../src_main/engine/mdl44_check.cpp#L2800) |
| `studio_legacy_rejection_test` | Проверяет версию, контрольную сумму и геометрию MDL 37 либо подстановку ERROR для MDL 32–36 | — | [Д](../src_main/engine/mdl44_check.cpp#L2782) |
| `studio_missing_model_test` | Проверяет подстановку ERROR для отсутствующей модели | — | [Д](../src_main/engine/mdl44_check.cpp#L2767) |
| `studio_model_flags_recompute_test` | Проверяет пересчёт флагов материалов текущей модели | Debug | [Д](../src_main/engine/modelloader.cpp#L3368) |
| `studio_model_query_interface_test` | Сравнивает интерфейсы запросов к студийной модели | — | [Д](../src_main/engine/mdl44_check.cpp#L2545) |
| `studio_native_decal_storage_test` | Проверяет создание декалей и владение их данными | — | [Д](../src_main/engine/mdl44_check.cpp#L1537) |
| `studio_native_header_test` | Проверяет отсутствие устаревшего заголовка-заглушки у новых моделей | — | [Д](../src_main/engine/mdl44_check.cpp#L2711) |
| `studio_render_interface_test` | Проверяет актуальное и прежнее имена интерфейса StudioRender | Debug | [Д](../src_main/engine/l_studio.cpp#L634) |
| `studio_rigid_bounds_cache_test` | Проверяет обновление границ при смене заголовка модели | — | [Д](../src_main/engine/mdl44_check.cpp#L1935) |
| `studio_static_prop_header_test` | Проверяет границы и освещение статического объекта без сетки для отрисовки | Debug | [Д](../src_main/engine/staticpropmgr.cpp#L387) |
| `studio_static_prop_proxy_test` | Проверяет прозрачность статического объекта, заданную прокси материала | Debug | [Д](../src_main/engine/staticpropmgr.cpp#L422) |
| `studio_virtual_layer_mapping_test` | Проверяет сопоставление автоматических слоёв и параметров позы дочерних моделей | — | [Д](../src_main/engine/mdl44_check.cpp#L1045) |
| `stuffcmds` | Выполняет команды с плюсом из аргументов запуска | — | [Д](../src_main/engine/cmd.cpp#L604) |
| `sv_precachegeneric` | Регистрирует файл в таблице предварительной загрузки сервера | — | [Д](../src_main/engine/sv_precache.cpp#L22) |
| `sv_precacheinfo` | Выводит таблицы предварительной загрузки сервера | — | [Д](../src_main/engine/sv_precache.cpp#L21) |
| `sv_precachemodel` | Добавляет модель в список предварительной загрузки | — | [Д](../src_main/engine/sv_precache.cpp#L23) |
| `sv_precachesound` | Добавляет звук в список предварительной загрузки | — | [Д](../src_main/engine/sv_precache.cpp#L24) |
| `sv_soundemitter_filecheck` | Находит отсутствующие WAV и файлы описаний звуков | — | [С](../src_main/game_shared/SoundEmitterSystem.cpp#L364) |
| `sv_soundemitter_flush` | Обновляет серверные определения звуков | — | [С](../src_main/game_shared/SoundEmitterSystem.cpp#L345) |

[К указателю](#указатель)

## Команды T-Z

| Команда | Назначение | Метки | Код |
| --- | --- | --- | --- |
| `tell` | Отправляет личное сообщение игроку | — | [Д](../src_main/engine/host_cmd.cpp#L1634) |
| `test_bitstring` | Проверяет класс битовой строки | Debug | [С](../src_main/dlls/bitstring.cpp#L239) |
| `Test_CreateEntity` | Создаёт тестовую сущность указанного класса | C | [С](../src_main/dlls/testfunctions.cpp#L57) |
| `test_dispatcheffect` | Вызывает клиентский эффект по имени с заданными параметрами | C | [С](../src_main/dlls/client.cpp#L619) |
| `Test_EHandle` | Проверяет ссылки EHandle на игровые сущности | C | [С](../src_main/game_shared/test_ehandle.cpp#L83) |
| `Test_InitRandomEntitySpawner` | Инициализирует тестовое создание случайных сущностей | C | [С](../src_main/dlls/test_stressentities.cpp#L146) |
| `Test_LoopCount` | Возвращается к метке цикла указанное число раз | — | [Д](../src_main/engine/testscriptmgr.cpp#L112) |
| `Test_LoopForNumSeconds` | Повторяет цикл в течение заданного времени в секундах | — | [Д](../src_main/engine/testscriptmgr.cpp#L113) |
| `Test_ProxyToggle_EnableProxy` | Включает тест переключения сетевого прокси | C | [С](../src_main/dlls/test_proxytoggle.cpp#L109) |
| `Test_ProxyToggle_EnsureValue` | Проверяет ожидаемое значение на клиенте в тесте прокси | C | [К](../src_main/cl_dll/c_test_proxytoggle.cpp#L76) |
| `Test_ProxyToggle_SetValue` | Задаёт тестовое значение сетевого прокси | C | [С](../src_main/dlls/test_proxytoggle.cpp#L110) |
| `Test_RandomChance` | Выполняет команду с заданной вероятностью от 0 до 100 процентов | — | [Д](../src_main/engine/testscriptmgr.cpp#L115) |
| `Test_RandomizeInPVS` | С заданной вероятностью в процентах переключает видимость тестовых сущностей | C | [С](../src_main/dlls/test_stressentities.cpp#L148) |
| `Test_RandomPlayerPosition` | Переносит игрока в случайную тестовую позицию | C | [С](../src_main/dlls/testfunctions.cpp#L58) |
| `Test_RemoveAllRandomEntities` | Удаляет все созданные тестом случайные сущности | C | [С](../src_main/dlls/test_stressentities.cpp#L149) |
| `Test_RunFrame` | Приостанавливает сценарий до конца кадра | — | [Д](../src_main/engine/testscriptmgr.cpp#L117) |
| `Test_SpawnRandomEntities` | Создаёт случайные тестовые сущности | C | [С](../src_main/dlls/test_stressentities.cpp#L147) |
| `Test_StartLoop` | Задаёт именованную точку начала цикла тестового сценария | — | [Д](../src_main/engine/testscriptmgr.cpp#L111) |
| `test_stringpool` | Проверяет пул строк CStringPool | Debug | [К+С](../src_main/public/stringpool.cpp#L100) |
| `Test_Wait` | Ждёт указанное число секунд в тестовом сценарии | — | [Д](../src_main/engine/testscriptmgr.cpp#L109) |
| `Test_WaitForCheckPoint` | Ждёт указанной контрольной точки теста | — | [Д](../src_main/engine/testscriptmgr.cpp#L118) |
| `testhudanim` | Запускает анимацию HUD по имени | C | [К](../src_main/cl_dll/hud.cpp#L769) |
| `thirdperson` | Включает вид от третьего лица | C | [К](../src_main/cl_dll/in_camera.cpp#L663) |
| `timedemo` | Измеряет скорость воспроизведения демо. После имени можно задать файл статистики и начальный кадр | — | [Д](../src_main/engine/cl_demo.cpp#L2815) |
| `timedemoquit` | Выполняет timedemo и завершает игру | — | [Д](../src_main/engine/cl_demo.cpp#L2816) |
| `timerefresh` | Измеряет скорость отрисовки при повороте обзора | — | [Д](../src_main/engine/gl_rmisc.cpp#L720) |
| `toggleconsole` | Открывает или закрывает консоль | — | [Д](../src_main/engine/console.cpp#L945) |
| `unbind` | Снимает назначение указанной клавиши | — | [Д](../src_main/engine/keys.cpp#L505) |
| `unbindall` | Удаляет все привязки клавиш | — | [Д](../src_main/engine/keys.cpp#L506) |
| `unpause` | Снимает паузу игры | — | [Д](../src_main/engine/host_cmd.cpp#L1636) |
| `use` | Выбирает оружие по имени класса | — | [С](../src_main/dlls/client.cpp#L659) |
| `user` | Выводит информацию об одном игроке | — | [Д](../src_main/engine/sv_main.cpp#L4718) |
| `users` | Показывает сведения об игроках сервера | — | [Д](../src_main/engine/sv_main.cpp#L4719) |
| `version` | Печатает версию движка и сборки | — | [Д](../src_main/engine/host_cmd.cpp#L1631) |
| `vgui_togglepanel` | Переключает видимость панели VGUI по имени | — | [Д](../src_main/engine/vgui_int.cpp#L398) |
| `vk_dlight` | Создаёт источник света для Vulkan. Укажите x y z, радиус, RGB и время в секундах | C | [Д](../src_main/engine/gl_rlight.cpp#L94) |
| `voice_showbanned` | Показывает список заглушённых участников голосового чата | — | [К](../src_main/game_shared/voice_status.cpp#L194) |
| `vprof` | Переключает профилировщик VProf | — | [Д](../src_main/engine/vprof_engine.cpp#L82) |
| `vprof_adddebuggroup1` | Добавляет тестовую группу профилирования | — | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L37) |
| `vprof_child` | Переходит к дочернему узлу VProf | — | [К](../src_main/cl_dll/vgui_VProfGraphPanel.cpp#L151) |
| `vprof_expand_all` | Раскрывает всё дерево профилировщика | — | [К](../src_main/cl_dll/vgui_vprofpanel.cpp#L99) |
| `vprof_generate_report` | Печатает отчёт VProf | — | [Д](../src_main/engine/vprof_engine.cpp#L134) |
| `vprof_generate_report_AI` | Выводит отчёт профилировщика для ИИ | — | [Д](../src_main/engine/vprof_engine.cpp#L141) |
| `vprof_generate_report_AI_only` | Ограничивает отчёт VProf группой ИИ | — | [Д](../src_main/engine/vprof_engine.cpp#L149) |
| `vprof_nextsibling` | Выбирает следующий узел VProf того же уровня | — | [К](../src_main/cl_dll/vgui_VProfGraphPanel.cpp#L149) |
| `vprof_off` | Останавливает профилирование | — | [Д](../src_main/engine/vprof_engine.cpp#L112) |
| `vprof_on` | Запускает профилирование | — | [Д](../src_main/engine/vprof_engine.cpp#L97) |
| `vprof_parent` | Переходит к родительскому узлу VProf | — | [К](../src_main/cl_dll/vgui_VProfGraphPanel.cpp#L150) |
| `vprof_prevsibling` | Выбирает предыдущий узел VProf того же уровня | — | [К](../src_main/cl_dll/vgui_VProfGraphPanel.cpp#L148) |
| `vprof_reset` | Сбрасывает накопленную статистику VProf | — | [Д](../src_main/engine/vprof_engine.cpp#L122) |
| `vprof_reset_peaks` | Сбрасывает только пиковые времена VProf | — | [Д](../src_main/engine/vprof_engine.cpp#L128) |
| `vprof_set_scope` | Выбирает область для отображения в VProf | — | [К](../src_main/cl_dll/vgui_vprofpanel.cpp#L108) |
| `vtune` | Управляет сбором выборок профилировщика VTune | — | [Д](../src_main/engine/cl_demo.cpp#L2822) |
| `wait` | Откладывает оставшиеся команды буфера до следующего кадра | — | [Д](../src_main/engine/cmd.cpp#L612) |
| `wc_air_edit_further` | Отодвигает точку размещения воздушного узла в режиме редактора | C | [С](../src_main/dlls/wcedit.cpp#L553) |
| `wc_air_edit_nearer` | Приближает точку размещения воздушного узла | C | [С](../src_main/dlls/wcedit.cpp#L568) |
| `wc_air_node_edit` | Переключает редактирование воздушных и наземных узлов | C | [С](../src_main/dlls/wcedit.cpp#L538) |
| `wc_create` | Создаёт узел навигации в точке прицеливания в режиме редактора | C | [С](../src_main/dlls/wcedit.cpp#L470) |
| `wc_destroy` | Удаляет указанный прицелом узел в режиме редактора | C | [С](../src_main/dlls/wcedit.cpp#L498) |
| `wc_destroy_undo` | Восстанавливает последний удалённый узел | C | [С](../src_main/dlls/wcedit.cpp#L515) |
| `wc_link_edit` | Переключает режим редактирования связей между узлами | C | [С](../src_main/dlls/wcedit.cpp#L592) |
| `writeip` | Сохраняет IP-фильтр в listip.cfg | — | [Д](../src_main/engine/sv_filter.cpp#L268) |

[К указателю](#указатель)

## Прямые команды сервера

Эти 12 имён обрабатываются отдельно через [ClientCommand](../src_main/dlls/client.cpp#L910) и игровые правила HL2. Для передачи нужен подключённый клиент. Некоторые команды предназначены для обмена между модулями и зависят от состояния игрока. В поиске `find` эти обработчики могут отсутствовать.

| Команда | Назначение | Код |
| --- | --- | --- |
| `emit` | Воспроизводит для игрока звук по имени. Без аргумента выбирает Test.Sound | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L1155) |
| `fade` | Применяет к экрану игрока тестовое цветное затемнение | [С](../src_main/dlls/client.cpp#L942) |
| `killtarget` | При включённом developer удаляет объекты по имени или классу. Без аргумента выбирает объект под прицелом | [С](../src_main/dlls/client.cpp#L935) |
| `SmokeGrenade` | Создаёт перед игроком тестовое облако дыма | [С](../src_main/dlls/player.cpp#L4679) |
| `specmode` | Выбирает режим наблюдения по номеру или переключает на следующий | [С](../src_main/dlls/player.cpp#L4742) |
| `specnext` | Переводит наблюдателя к следующему игроку | [С](../src_main/dlls/player.cpp#L4774) |
| `specprev` | Переводит наблюдателя к предыдущему игроку | [С](../src_main/dlls/player.cpp#L4786) |
| `spectate` | Переводит игрока в наблюдатели с потерей снаряжения и гибелью живого персонажа | [С](../src_main/dlls/player.cpp#L4722) |
| `te` | Запускает тест временной сущности. Аргумент stop удаляет тестовые объекты te_tester | [С](../src_main/dlls/client.cpp#L947) |
| `vban` | Передаёт серверу битовую маску заглушённых участников голосового чата | [С](../src_main/game_shared/voice_gamemgr.cpp#L157) |
| `vehicleRole` | Меняет место игрока в транспорте по номеру роли, если оно свободно | [С](../src_main/dlls/player.cpp#L4698) |
| `VModEnable` | Уведомляет сервер о состоянии голосовой связи клиента, 0 или 1 | [С](../src_main/game_shared/voice_gamemgr.cpp#L180) |

[К указателю](#указатель)

## Переменные A-B

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `_fov` | `0` | Автоматическая передача серверу команды fov | — | [К](../src_main/cl_dll/hud_redraw.cpp#L44) |
| `ai_ally_manager_debug` | `0` | Диагностика управления союзниками | — | [С](../src_main/dlls/hl2_dll/ai_allymanager.cpp#L14) |
| `ai_debug_medic` | `0` | Диагностика решений медика о лечении | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L49) |
| `ai_debug_readiness` | `0` | Отображение боевой готовности граждан | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L40) |
| `ai_debugscriptconditions` | `0` | Диагностика условий ai_script_conditions | — | [С](../src_main/dlls/ai_scriptconditions.cpp#L16) |
| `ai_drawbattlelines` | `0` | Отрисовка линий фронта для поведения в обороне | C | [С](../src_main/dlls/ai_behavior_standoff.cpp#L22) |
| `ai_lead_time` | `0.09` | Время упреждения при стрельбе NPC по движущейся цели | — | [С](../src_main/dlls/ai_basenpc.cpp#L112) |
| `ai_newgroundturret` | `0` | Выбор варианта поведения наземной турели | — | [С](../src_main/dlls/hl2_dll/npc_turret_ground.cpp#L31) |
| `ai_norebuildgraph` | `0` | Запрет автоматического перестроения навигационного графа | — | [С](../src_main/dlls/ai_networkmanager.cpp#L60) |
| `ai_reaction_delay_alert` | `0.1` | Задержка реакции настороженного NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L104) |
| `ai_reaction_delay_idle` | `0.3` | Задержка реакции спокойного NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L103) |
| `ai_readiness_decay` | `120` | Время снижения уровня боевой готовности граждан | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L39) |
| `ai_report_task_timings_on_limit` | `0` | Вывод длительности задач при превышении лимита времени ИИ | A | [С](../src_main/dlls/ai_basenpc.cpp#L5983) |
| `ai_shot_bias` | `1.0` | Смещение распределения попаданий NPC к центру конуса | — | [С](../src_main/dlls/ai_basenpc.cpp#L108) |
| `ai_shot_bias_max` | `1.0` | Верхняя граница смещения при стрельбе NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L110) |
| `ai_shot_bias_min` | `-1.0` | Нижняя граница смещения при стрельбе NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L109) |
| `ai_shot_stats` | `0` | Сбор статистики попаданий NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L113) |
| `ai_shot_stats_term` | `300` | Число проб для расчёта статистики стрельбы | — | [С](../src_main/dlls/ai_basenpc.cpp#L114) |
| `ai_spread_cone_focus_time` | `0.6` | Время сужения конуса разброса при прицеливании | — | [С](../src_main/dlls/ai_basenpc.cpp#L105) |
| `ai_spread_defocused_cone_multiplier` | `3.0` | Множитель разброса до завершения прицеливания | — | [С](../src_main/dlls/ai_basenpc.cpp#L106) |
| `ai_spread_pattern_focus_time` | `0.8` | Время стабилизации распределения выстрелов | — | [С](../src_main/dlls/ai_basenpc.cpp#L111) |
| `ai_think_limit_label` | `0` | Подпись NPC при превышении лимита времени на расчёт ИИ | A | [С](../src_main/dlls/ai_basenpc.cpp#L5984) |
| `ai_use_clipped_paths` | `0` | Использование обрезанных маршрутов навигатором NPC | — | [С](../src_main/dlls/ai_navigator.cpp#L2691) |
| `allow_spectators` | `1.0` | Разрешение перехода в наблюдатели | R | [К+С](../src_main/game_shared/gamevars_shared.cpp#L17) |
| `bgmvolume` | `1` | Громкость фоновой музыки CD | A | [Д](../src_main/engine/cd.cpp#L17) |
| `brightness` | `0` | Яркость изображения | — | [Д](../src_main/engine/matsys_interface.cpp#L115) |
| `budget_averages_window` | `30` | Число кадров для усреднения времени в панели budget | A | [К](../src_main/cl_dll/vgui_BudgetBarGraphPanel.cpp#L15) |
| `budget_bargraph_range` | `30.0` | Временная шкала столбцов budget в долях секунды 1/N | A | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L55) |
| `budget_history_range` | `15.0` | Диапазон истории budget в долях секунды 1/N | A | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L54) |
| `budget_old` | `0` | Старый вариант панели budget | — | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L80) |
| `budget_panel_bottom_of_history_fraction` | `.25` | Доля высоты панели для нижней границы истории, от 0 до 1 | A | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L60) |
| `budget_panel_height` | `384` | Высота панели budget в пикселях | A | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L59) |
| `budget_panel_width` | `512` | Ширина панели budget в пикселях | A | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L58) |
| `budget_panel_x` | `0` | Отступ панели budget от левого края | A | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L56) |
| `budget_panel_y` | `20` | Отступ панели budget от верхнего края | A | [К](../src_main/cl_dll/vgui_BudgetPanel.cpp#L57) |
| `budget_peaks_window` | `30` | Число кадров для расчёта пиков времени | A | [К](../src_main/cl_dll/vgui_BudgetBarGraphPanel.cpp#L14) |
| `budget_show_averages` | `0` | Средние значения по группам затрат | A | [К](../src_main/cl_dll/vgui_BudgetBarGraphPanel.cpp#L17) |
| `budget_show_history` | `1` | График истории затрат времени | A | [К](../src_main/cl_dll/vgui_BudgetHistoryPanel.cpp#L13) |
| `budget_show_peaks` | `1` | Пиковые значения на панели budget | A | [К](../src_main/cl_dll/vgui_BudgetBarGraphPanel.cpp#L16) |
| `bugbait_distract_time` | `5` | Время отвлечения цели феромонами | — | [С](../src_main/dlls/hl2_dll/grenade_bugbait.cpp#L117) |
| `bugbait_hear_radius` | `2500` | Радиус слышимости приманки для муравьиных львов | — | [С](../src_main/dlls/hl2_dll/grenade_bugbait.cpp#L116) |
| `bugbait_radius` | `512` | Радиус действия разбитой приманки | — | [С](../src_main/dlls/hl2_dll/grenade_bugbait.cpp#L115) |
| `building_cubemaps` | `0` | Служебный признак построения кубических карт | — | [Д](../src_main/engine/gl_rmisc.cpp#L54), [Ш](../src_main/materialsystem/stdshaders/lightmappedgeneric_HDR.cpp#L15) |
| `bulletspeed` | `6000` | Скорость пули снайпера | — | [С](../src_main/dlls/hl2_dll/proto_sniper.cpp#L38) |

[К указателю](#указатель)

## Переменные C

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `c_maxdistance` | `200` | Максимальное удаление камеры от игрока | A | [К](../src_main/cl_dll/in_camera.cpp#L37) |
| `c_maxpitch` | `90` | Верхний предел вертикального угла камеры | A | [К](../src_main/cl_dll/in_camera.cpp#L33) |
| `c_maxyaw` | `135` | Верхний предел поворота камеры по горизонтали | A | [К](../src_main/cl_dll/in_camera.cpp#L35) |
| `c_mindistance` | `30` | Минимальное удаление камеры от игрока | A | [К](../src_main/cl_dll/in_camera.cpp#L38) |
| `c_minpitch` | `0` | Нижний предел вертикального угла камеры | A | [К](../src_main/cl_dll/in_camera.cpp#L34) |
| `c_minyaw` | `-135` | Нижний предел поворота камеры по горизонтали | A | [К](../src_main/cl_dll/in_camera.cpp#L36) |
| `c_orthoheight` | `100` | Высота области ортографической камеры | A | [К](../src_main/cl_dll/in_camera.cpp#L40) |
| `c_orthowidth` | `100` | Ширина области ортографической камеры | A | [К](../src_main/cl_dll/in_camera.cpp#L39) |
| `cam_command` | `0` | Запрос смены режима камеры | A | [К](../src_main/cl_dll/in_camera.cpp#L27) |
| `cam_idealdist` | `64` | Целевая дистанция камеры третьего лица | A | [К](../src_main/cl_dll/in_camera.cpp#L31) |
| `cam_idealpitch` | `0` | Целевой наклон камеры третьего лица | A | [К](../src_main/cl_dll/in_camera.cpp#L30) |
| `cam_idealyaw` | `90` | Целевой поворот камеры третьего лица | A | [К](../src_main/cl_dll/in_camera.cpp#L29) |
| `cam_snapto` | `0` | Мгновенный переход камеры к целевому ракурсу | A | [К](../src_main/cl_dll/in_camera.cpp#L28) |
| `cc_linger_time` | `2.0` | Дополнительное время показа субтитров | A ? | [К](../src_main/cl_dll/hud_closecaption.cpp#L28) |
| `cl_alwayscopyframebuffertotexture` | `1` | Принудительное копирование буфера кадра в текстуру | — | [К](../src_main/cl_dll/view_scene.cpp#L54) |
| `cl_anglespeedkey` | `0.67` | Множитель скорости поворота при удержании клавиши ускорения | — | [К](../src_main/cl_dll/in_main.cpp#L48) |
| `cl_backspeed` | `400` | Скорость движения назад, запрашиваемая клиентом | A | [К](../src_main/cl_dll/in_main.cpp#L56) |
| `cl_bob` | `0.002` | Амплитуда покачивания при движении | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L145) |
| `cl_bobcycle` | `0.8` | Период покачивания при движении | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L144) |
| `cl_bobup` | `0.5` | Доля цикла покачивания, приходящаяся на подъём | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L146) |
| `cl_captions` | `0` | Субтитры для речи | A | [Д](../src_main/engine/cl_main.cpp#L106) |
| `cl_cmdbackup` | `2` | Число предыдущих команд, дублируемых в пакете для защиты от потерь | A | [Д](../src_main/engine/cl_main.cpp#L104) |
| `cl_cmdrate` | `30` | Максимальное число пакетов команд от клиента за секунду | A | [Д](../src_main/engine/cl_main.cpp#L103) |
| `cl_copyframebuffertotexture` | `1` | Копирование кадра в текстуру для экранных эффектов | — | [К](../src_main/cl_dll/view_scene.cpp#L53) |
| `cl_deltatrace` | `0` | Вывод создания и удаления сетевых сущностей | — | [Д](../src_main/engine/cl_ents_parse.cpp#L80) |
| `cl_detaildist` | `1200` | Дальность видимости мелких декоративных объектов | Лок. | [К](../src_main/cl_dll/detailobjectsystem.cpp#L1016) |
| `cl_detailfade` | `400` | Протяжённость зоны плавного исчезновения мелких объектов | Лок. | [К](../src_main/cl_dll/detailobjectsystem.cpp#L1017) |
| `cl_drawhud` | `1` | Отрисовка интерфейса игрока | — | [К](../src_main/cl_dll/view_scene.cpp#L93) |
| `cl_drawleaf` | `-1` | Отладочное отображение листа BSP на клиенте | — | [К](../src_main/cl_dll/clientleafsystem.cpp#L27) |
| `cl_drawmaterial` | `""` | Имя материала для наложения на кадр | — | [К](../src_main/cl_dll/view_scene.cpp#L61) |
| `cl_drawshadowtexture` | `0` | Отладочный вывод текстуры тени | — | [К](../src_main/cl_dll/view_scene.cpp#L73) |
| `cl_ejectbrass` | `0` | Выброс гильз при стрельбе | — | [К](../src_main/cl_dll/c_te_legacytempents.cpp#L51) |
| `cl_entityreport` | `0` | Отчёт о состоянии клиентских сущностей | — | [Д](../src_main/engine/cl_entityreport.cpp#L21) |
| `cl_flushentitypacket` | `0` | Принудительный сброс пакета сущностей для диагностики | — | [Д](../src_main/engine/cl_ents_parse.cpp#L79) |
| `cl_forcepreload` | `0` | Принудительная предварительная загрузка ресурсов клиента | A | [Д](../src_main/engine/cl_main.cpp#L123) |
| `cl_forwardspeed` | `400` | Запрашиваемая скорость движения вперёд | A | [К](../src_main/cl_dll/in_main.cpp#L55) |
| `cl_idealpitchscale` | `0.8` | Коэффициент автоматического наклона взгляда | A | [К](../src_main/cl_dll/prediction.cpp#L35) |
| `cl_interp` | `0.1` | Задержка интерполяции координат объектов в секундах | — | [Д](../src_main/engine/cl_main.cpp#L102) |
| `cl_interpolate` | `1.0` | Интерполяция движения сетевых сущностей | — | [К](../src_main/cl_dll/c_baseentity.cpp#L42) |
| `cl_lagcomp_errorcheck` | `0` | Индекс другого игрока для проверки ошибок координат | ? | [К](../src_main/cl_dll/in_main.cpp#L62) |
| `cl_lagcompensation` | `0` | Запрос серверной компенсации задержки при стрельбе | — | [К](../src_main/cl_dll/prediction.cpp#L31) |
| `cl_leveloverview` | `0` | Обзор карты сверху и его масштаб | — | [К](../src_main/cl_dll/view.cpp#L76) |
| `cl_LocalNetworkBackdoor` | `1` | Упрощённая передача сетевых данных в одиночной игре | — | [Д](../src_main/engine/cl_main.cpp#L125) |
| `cl_logofile` | `smscorch1` | Файл логотипа игрока для нанесения на поверхности | A | [Д](../src_main/engine/cl_main.cpp#L124) |
| `cl_maxrenderable_dist` | `3000` | Предельная дистанция отрисовки от камеры | — | [К](../src_main/cl_dll/view_scene.cpp#L55) |
| `cl_mdl44_hitbox_pose_autotest` | `0` | Автотест хитбоксов MDL 44 при загрузке гражданина | Debug | [К](../src_main/cl_dll/c_baseanimating.cpp#L53) |
| `cl_mdl44_ragdoll_debug` | `0` | Журнал координат корня физической модели MDL 44 | — | [К](../src_main/cl_dll/ragdoll.cpp#L25) |
| `cl_mouseenable` | `1` | Разрешение игрового ввода мышью | — | [К](../src_main/cl_dll/in_mouse.cpp#L299) |
| `cl_packettrace` | `1` | Подробная запись сетевых пакетов в файл большого объёма | — | [Д](../src_main/engine/cl_ents_parse.cpp#L81) |
| `cl_pclass` | `""` | Выбор сущности для отчёта по имени класса предсказания | — | [К](../src_main/cl_dll/prediction.cpp#L39) |
| `cl_pdump` | `-1` | Индекс сущности для вывода данных предсказания | — | [К](../src_main/cl_dll/prediction.cpp#L38) |
| `cl_phys_timescale` | `1` | Масштаб времени клиентской физики, включая тела персонажей | — | [К](../src_main/cl_dll/physics.cpp#L27) |
| `cl_pitchdown` | `89` | Предельный угол взгляда вниз | — | [К](../src_main/cl_dll/in_main.cpp#L51) |
| `cl_pitchspeed` | `225` | Скорость вертикального поворота клавишами | — | [К](../src_main/cl_dll/in_main.cpp#L50) |
| `cl_pitchup` | `89` | Предельный угол взгляда вверх | — | [К](../src_main/cl_dll/in_main.cpp#L52) |
| `cl_pred_optimize` | `2` | Уровень оптимизации повторного расчёта предсказаний | — | [К](../src_main/cl_dll/prediction.cpp#L40) |
| `cl_predict` | `1` | Предсказание движения на клиенте | — | [К](../src_main/cl_dll/prediction.cpp#L29) |
| `cl_predictionlist` | `0` | Список сущностей с активным предсказанием | — | [К](../src_main/cl_dll/prediction.cpp#L36) |
| `cl_predictweapons` | `1` | Предсказание эффектов оружия | — | [К](../src_main/cl_dll/prediction.cpp#L30) |
| `cl_ragdoll_collide` | `0` | Столкновения физических тел персонажей на клиенте | — | [К](../src_main/cl_dll/physics.cpp#L222) |
| `cl_resend` | `6` (1.5…20) | Интервал между попытками подключения в секундах | — | [Д](../src_main/engine/cl_main.cpp#L111) |
| `cl_rollangle` | `2` | Максимальный наклон вида при боковом движении | ? | [К](../src_main/cl_dll/view.cpp#L58) |
| `cl_rollspeed` | `200` | Боковая скорость для максимального наклона вида | ? | [К](../src_main/cl_dll/view.cpp#L57) |
| `cl_script_intro_debug` | `0` | Журнал состояния камер и смешивания вступительной сцены | — | [К](../src_main/cl_dll/view_scene.cpp#L88) |
| `cl_script_intro_force_mode` | `-1` | Режим вступления. −1 следует сцене, 7 и 8 выбирают первую и вторую камеры | — | [К](../src_main/cl_dll/view_scene.cpp#L89) |
| `cl_show_bloodspray` | `1` | Отображение брызг крови | — | [К](../src_main/cl_dll/fx_blood.cpp#L30) |
| `cl_show_splashes` | `1` | Отображение всплесков воды | — | [К](../src_main/cl_dll/fx_water.cpp#L29) |
| `cl_showdecodecount` | `0` | Счётчик декодированных сетевых свойств | — | [Д](../src_main/engine/cl_ents_parse.cpp#L83) |
| `cl_showerror` | `0` | Ошибки предсказания. При 2 выводятся изменения отдельных полей | — | [К](../src_main/cl_dll/prediction.cpp#L32) |
| `cl_showevents` | `0` | Вывод срабатывания событий в консоль | — | [Д](../src_main/engine/cl_parse_event.cpp#L15) |
| `cl_showfps` | `0` | Счётчик кадров в секунду. 1 показывает текущее значение, 2 сглаженное | — | [К](../src_main/cl_dll/vgui_fpspanel.cpp#L28) |
| `cl_showmessages` | `0` | Вывод сетевых сообщений в отладочную консоль | — | [Д](../src_main/engine/cl_main.cpp#L105) |
| `cl_shownet` | `0` | Детализация сетевого обмена от 0 до 2 | — | [Д](../src_main/engine/cl_main.cpp#L108) |
| `cl_showpos` | `0` | Координаты игрока в верхней части экрана | — | [К](../src_main/cl_dll/vgui_fpspanel.cpp#L29) |
| `cl_ShowSunVectors` | `0` | Отладочное отображение направлений на солнце | ? | [К](../src_main/cl_dll/glow_overlay.cpp#L20) |
| `cl_sidespeed` | `400` | Запрашиваемая скорость движения вбок | — | [К](../src_main/cl_dll/in_main.cpp#L53) |
| `cl_slist` | `10` | Время ожидания ответов при поиске серверов в секундах | — | [Д](../src_main/engine/cl_main.cpp#L112) |
| `cl_smooth` | `1` | Сглаживание положения камеры после ошибки предсказания | — | [К](../src_main/cl_dll/prediction.cpp#L33) |
| `cl_smoothtime` | `0.1` | Длительность коррекции камеры в секундах | — | [К](../src_main/cl_dll/prediction.cpp#L34) |
| `cl_solid_players` | `1` | Учёт столкновений с игроками при предсказании движения | ? | [К](../src_main/cl_dll/movehelper_client.cpp#L17) |
| `cl_spewscriptintro` | `0` | Вывод хода сценарной вступительной сцены | — | [С](../src_main/dlls/script_intro.cpp#L178) |
| `cl_starfield_diameter` | `128.0` | Диаметр области появления частиц звёздного поля | — | [К](../src_main/cl_dll/hl2_hud/c_env_starfield.cpp#L16) |
| `cl_starfield_distance` | `256.0` | Расстояние от камеры до центра звёздного поля | — | [К](../src_main/cl_dll/hl2_hud/c_env_starfield.cpp#L17) |
| `cl_studio_follow_bones_autotest` | `0` | Автотест объединения костей при загрузке гражданина | Debug | [К](../src_main/cl_dll/c_baseanimating.cpp#L54) |
| `cl_timeout` | `305` | Время без пакетов от сервера до отключения в секундах | A | [Д](../src_main/engine/cl_main.cpp#L107) |
| `cl_updaterate` | `20` | Запрашиваемая частота обновлений от сервера в секунду | A U | [Д](../src_main/engine/cl_main.cpp#L120) |
| `cl_upspeed` | `320` | Запрашиваемая скорость вертикального перемещения | A | [К](../src_main/cl_dll/in_main.cpp#L54) |
| `cl_winddir` | `0` | Угол направления ветра для погодных эффектов | — | [К](../src_main/cl_dll/c_effects.cpp#L22) |
| `cl_windspeed` | `0` | Множитель скорости ветра для погодных эффектов | — | [К](../src_main/cl_dll/c_effects.cpp#L23) |
| `cl_yawspeed` | `210` | Скорость поворота клавишами по горизонтали | — | [К](../src_main/cl_dll/in_main.cpp#L49) |
| `clientport` | `27005` | Порт клиента по умолчанию | — | [Д](../src_main/engine/net_ws.cpp#L68) |
| `closecaption` | `0` | Включение субтитров | A | [К](../src_main/cl_dll/hud_closecaption.cpp#L27) |
| `combine_spawn_health` | `1` | Разрешает выпадение предметов лечения у солдат Альянса | — | [С](../src_main/dlls/hl2_dll/npc_combines.cpp#L31) |
| `con_notifytime` | `8` | Время показа недавних сообщений поверх игры | — | [Д](../src_main/engine/console.cpp#L115) |
| `con_nprint_bgalpha` | `128` | Непрозрачность фона отладочных строк NPrint | — | [Д](../src_main/engine/console.cpp#L816) |
| `con_nprint_bgborder` | `5` | Отступ вокруг текста NPrint | — | [Д](../src_main/engine/console.cpp#L817) |
| `con_trace` | `0` | При 0 сообщения консоли также передаются в отладочный вывод | — | [Д](../src_main/engine/console.cpp#L114) |
| `contimes` | `6` | Число последних строк консоли на экране | — | [Д](../src_main/engine/console.cpp#L117) |
| `coop` | `0` | Признак кооперативного режима | S | [Д](../src_main/engine/host.cpp#L239) |
| `crosshair` | `1` | Отображение прицела | A | [К](../src_main/cl_dll/hud_crosshair.cpp#L19) |

[К указателю](#указатель)

## Переменные D-F

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `deathmatch` | `0` | Выбор режима deathmatch | S | [Д](../src_main/engine/host.cpp#L238) |
| `debug_physimpact` | `0` | Диагностика физического воздействия phys_impact | — | [С](../src_main/dlls/physobj.cpp#L862) |
| `decalfrequency` | `10` | Минимальный интервал между нанесениями логотипа игрока | S | [С](../src_main/dlls/game.cpp#L36) |
| `default_fov` | `75` | Базовый угол обзора игрока | — | [К](../src_main/cl_dll/hl2_hud/hl2_clientmode.cpp#L17) |
| `demo_debug` | `0` | Диагностика воспроизведения демо | — | [Д](../src_main/engine/cl_demo.cpp#L50) |
| `demo_fastforwardfinalspeed` | `20` | Конечная скорость перемотки демо | — | [Д](../src_main/engine/cl_demo.cpp#L62) |
| `demo_fastforwardramptime` | `5` | Время разгона перемотки в секундах | — | [Д](../src_main/engine/cl_demo.cpp#L63) |
| `demo_fastforwardstartspeed` | `2` | Начальная скорость перемотки демо | — | [Д](../src_main/engine/cl_demo.cpp#L61) |
| `demo_interpolateview` | `1` | Интерполяция камеры при просмотре демо | — | [Д](../src_main/engine/cl_demo.cpp#L1376) |
| `demo_recordcommands` | `1` | Включение консольных команд в запись демо | — | [Д](../src_main/engine/cl_demo.cpp#L49) |
| `developer` | 0 / 1 | Уровень диагностических сообщений разработчика | — | [Д Debug](../src_main/engine/host.cpp#L232), [Д Release](../src_main/engine/host.cpp#L234) |
| `disp_dynamic` | `0` | Динамическое обновление геометрии рельефа | — | [Д](../src_main/engine/disp_interface.cpp#L797) |
| `disp_modlimit` | `80` | Общий предел изменения поверхности рельефа | — | [Д](../src_main/engine/terrainmod_functions.cpp#L12) |
| `disp_modlimit_down` | `20` | Максимальное смещение рельефа вниз | — | [Д](../src_main/engine/terrainmod_functions.cpp#L14) |
| `disp_modlimit_up` | `80` | Максимальное смещение рельефа вверх | — | [Д](../src_main/engine/terrainmod_functions.cpp#L13) |
| `disp_numiterations` | `1` | Число итераций обработки рельефа | — | [Д](../src_main/engine/disp_interface.cpp#L796) |
| `displaysoundlist` | `0` | Отладочный вывод списка звуков, воспринимаемых ИИ | — | [С](../src_main/dlls/game.cpp#L20) |
| `dog_debug` | `0` | Диагностика поведения Пса | — | [С](../src_main/dlls/hl2_dll/npc_dog.cpp#L228) |
| `dog_max_wait_time` | `7` | Максимальное время ожидания Пса | — | [С](../src_main/dlls/hl2_dll/npc_dog.cpp#L227) |
| `dsp_explosion_effect_duration` | `4` | Длительность звона в ушах после взрыва | — | [С](../src_main/dlls/player.cpp#L58) |
| `dsp_facingaway` | `0` | Профиль обработки звуков, направленных от слушателя | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L5277) |
| `dsp_off` | `0` | Отключает цифровую обработку звука | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L5299) |
| `dsp_player` | `0` | Профиль эффектов, действующих на самого игрока | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L5276) |
| `dsp_room` | `0` | Профиль акустики помещения для удалённых звуков | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L5274) |
| `dsp_stereo` | `0` | Раздельная обработка стереоканалов эффектами DSP | A | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L5301) |
| `dsp_water` | `0` | Подводный профиль звука | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L5275) |
| `dtwarning` | `0` | Предупреждения о сетевых таблицах данных | — | [Д](../src_main/engine/dt.cpp#L28) |
| `dtwatchent` | `-1` | Индекс сущности для отслеживания сетевых изменений | — | [Д](../src_main/engine/dt.cpp#L26) |
| `dtwatchvar` | `""` | Имя отслеживаемого сетевого свойства | — | [Д](../src_main/engine/dt.cpp#L27) |
| `dust_explosion` | `0` | Тестовый эффект пыли при взрыве гранаты AR2 | — | [С](../src_main/dlls/hl2_dll/grenade_ar2.cpp#L29) |
| `ent_debugkeys` | `""` | Ключи сущностей для отладочного вывода | — | [С](../src_main/dlls/baseentity.cpp#L534) |
| `ent_developer` | `0` | Диагностика работы сущностей | — | [Д](../src_main/engine/host.cpp#L236) |
| `fakelag` | `0` | Искусственная задержка входящих пакетов в мс, включая локальное соединение | — | [Д](../src_main/engine/net_ws.cpp#L70) |
| `fakeloss` | `0` | Имитируемый процент потерь пакетов | — | [Д](../src_main/engine/net_ws.cpp#L71) |
| `fire_absorbrate` | `3` | Скорость поглощения тепла огнём | — | [С](../src_main/dlls/fire.cpp#L33) |
| `fire_dmgbase` | `1` | Базовый урон от огня | — | [С](../src_main/dlls/fire.cpp#L39) |
| `fire_dmginterval` | `1.0` | Интервал нанесения урона огнём | — | [С](../src_main/dlls/fire.cpp#L41) |
| `fire_dmgscale` | `0.1` | Множитель урона от огня | — | [С](../src_main/dlls/fire.cpp#L38) |
| `fire_extabsorb` | `5` | Поглощение тепла при тушении | — | [С](../src_main/dlls/fire.cpp#L35) |
| `fire_extinguisher_debug` | `0` | Визуализация работы огнетушителя | — | [С](../src_main/dlls/hl2_dll/weapon_extinguisher.cpp#L20) |
| `fire_extinguisher_distance` | `200` | Дальность струи огнетушителя | — | [С](../src_main/dlls/hl2_dll/weapon_extinguisher.cpp#L22) |
| `fire_extinguisher_explode_radius` | `256` | Радиус действия взорвавшегося огнетушителя | — | [С](../src_main/dlls/hl2_dll/weapon_extinguisher.cpp#L24) |
| `fire_extinguisher_explode_strength` | `0.3` | Сила тушения при взрыве огнетушителя | — | [С](../src_main/dlls/hl2_dll/weapon_extinguisher.cpp#L25) |
| `fire_extinguisher_radius` | `45` | Радиус тушения струёй огнетушителя | — | [С](../src_main/dlls/hl2_dll/weapon_extinguisher.cpp#L21) |
| `fire_extinguisher_strength` | `0.97` | Сила струи огнетушителя | — | [С](../src_main/dlls/hl2_dll/weapon_extinguisher.cpp#L23) |
| `fire_extscale` | `12` | Масштаб эффекта тушения | — | [С](../src_main/dlls/fire.cpp#L34) |
| `fire_growthrate` | `1.0` | Скорость роста огня | — | [С](../src_main/dlls/fire.cpp#L40) |
| `fire_heatscale` | `1.0` | Множитель тепла, передаваемого огнём | — | [С](../src_main/dlls/fire.cpp#L36) |
| `fire_incomingheatscale` | `0.1` | Множитель поступающего тепла | — | [С](../src_main/dlls/fire.cpp#L37) |
| `fire_maxabsorb` | `50` | Верхняя граница поглощения тепла | — | [С](../src_main/dlls/fire.cpp#L32) |
| `flex_expression` | `-` | Имя выражения лица для системы мимики | — | [С](../src_main/dlls/baseflex.cpp#L985) |
| `flex_looktime` | `5` | Время удержания взгляда актёра | — | [С](../src_main/dlls/genericactor.cpp#L31) |
| `flex_maxawaytime` | `1.0` | Максимальное время взгляда в сторону | ? | [С](../src_main/dlls/ai_baseactor.cpp#L16) |
| `flex_maxplayertime` | `7` | Максимальное время взгляда на игрока | — | [С](../src_main/dlls/ai_baseactor.cpp#L14) |
| `flex_minawaytime` | `0.5` | Минимальное время взгляда в сторону | ? | [С](../src_main/dlls/ai_baseactor.cpp#L15) |
| `flex_minplayertime` | `5` | Минимальное время взгляда на игрока | — | [С](../src_main/dlls/ai_baseactor.cpp#L13) |
| `flex_rules` | `1` | Применение правил мимики модели | A | [К](../src_main/cl_dll/c_baseflex.cpp#L95) |
| `flex_smooth` | `1` | Сглаживание весов мимической анимации | — | [К](../src_main/cl_dll/c_baseflex.cpp#L16) |
| `flex_talk` | `0` | Управление речевой мимикой актёра | — | [С](../src_main/dlls/baseflex.cpp#L986) |
| `fog_color` | `-1 -1 -1` | Цвет тумана в игровом мире | — | [К](../src_main/cl_dll/view_scene.cpp#L1230) |
| `fog_colorskybox` | `-1 -1 -1` | Цвет тумана в трёхмерном небе | — | [К](../src_main/cl_dll/view_scene.cpp#L1234) |
| `fog_enable` | `1` | Туман в игровом мире | — | [К](../src_main/cl_dll/view_scene.cpp#L1231) |
| `fog_enable_water_fog` | `1` | Туман воды | — | [Д](../src_main/engine/gl_rsurf.cpp#L140) |
| `fog_enableskybox` | `1` | Туман в трёхмерном небе | — | [К](../src_main/cl_dll/view_scene.cpp#L1235) |
| `fog_end` | `-1` | Дистанция полной плотности тумана | — | [К](../src_main/cl_dll/view_scene.cpp#L1229) |
| `fog_endskybox` | `-1` | Конец диапазона тумана в небе | — | [К](../src_main/cl_dll/view_scene.cpp#L1233) |
| `fog_override` | `0` | Принудительное применение консольных настроек тумана поверх настроек карты | — | [К](../src_main/cl_dll/view_scene.cpp#L1226) |
| `fog_start` | `-1` | Расстояние до начала тумана | — | [К](../src_main/cl_dll/view_scene.cpp#L1228) |
| `fog_startskybox` | `-1` | Начало диапазона тумана в небе | — | [К](../src_main/cl_dll/view_scene.cpp#L1232) |
| `fps_max` | `300` | Верхняя граница частоты кадров | — | [Д](../src_main/engine/host.cpp#L179) |
| `func_breakdmg_bullet` | `0.5` | Множитель урона пулями по разрушаемым объектам | — | [С](../src_main/dlls/props.cpp#L222) |
| `func_breakdmg_club` | `1.5` | Множитель урона ударами по разрушаемым объектам | — | [С](../src_main/dlls/props.cpp#L223) |
| `func_breakdmg_explosive` | `1.25` | Множитель урона взрывами по разрушаемым объектам | — | [С](../src_main/dlls/props.cpp#L224) |

[К указателю](#указатель)

## Переменные G-L

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `g_debug_antlion` | `0` | Диагностика муравьиного льва | — | [С](../src_main/dlls/hl2_dll/npc_antlion.cpp#L53) |
| `g_debug_antlionguard` | `0` | Диагностика стража муравьиных львов | — | [С](../src_main/dlls/hl2_dll/npc_antlionguard.cpp#L41) |
| `g_debug_assassin` | `0` | Диагностика ассасина | ? | [С](../src_main/dlls/hl2_dll/npc_assassin.cpp#L20) |
| `g_debug_basehelicopter` | `0` | Диагностика базового ИИ вертолёта | C | [С](../src_main/dlls/hl2_dll/cbasehelicopter.cpp#L33) |
| `g_debug_combine_camera` | `0` | Диагностика камеры Альянса | — | [С](../src_main/dlls/hl2_dll/npc_combinecamera.cpp#L41) |
| `g_debug_dynamicresupplies` | `0` | Диагностика динамической выдачи припасов | — | [С](../src_main/dlls/hl2_dll/item_dynamic_resupply.cpp#L20) |
| `g_debug_gunship` | `0` | Диагностика штурмовика Альянса | C | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L130) |
| `g_debug_headcrab` | `0` | Диагностика хедкраба | C | [С](../src_main/dlls/hl2_dll/npc_headcrab.cpp#L47) |
| `g_debug_physcannon` | `0` | Диагностика гравипушки | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L31) |
| `g_debug_trackpather` | `0` | Диагностика движения по заданному пути | C | [С](../src_main/dlls/ai_trackpather.cpp#L17) |
| `g_debug_turret` | `0` | Диагностика турели | — | [С](../src_main/dlls/hl2_dll/npc_turret_floor.cpp#L27) |
| `g_debug_turret_ceiling` | `0` | Диагностика потолочной турели | — | [С](../src_main/dlls/hl2_dll/npc_turret_ceiling.cpp#L24) |
| `g_debug_vehiclebase` | `0` | Диагностика базовой физики транспорта | C ? | [С](../src_main/dlls/hl2_dll/vehicle_base.cpp#L20) |
| `g_debug_vehicledriver` | `0` | Диагностика водителя транспорта | C | [С](../src_main/dlls/hl2_dll/npc_vehicledriver.cpp#L33) |
| `g_debug_vehiclesound` | `0` | Диагностика звуков транспорта | C | [С](../src_main/dlls/hl2_dll/vehicle_baseserver.cpp#L25) |
| `game_speeds` | `0` | Профилирование времени выполнения игрового кода | — | [Д+К+С](../src_main/public/measure_section.cpp#L31) |
| `gamma` | `2.2` | Гамма изображения | — | [Д](../src_main/engine/matsys_interface.cpp#L114) |
| `gc` | `gunship_crash` | Имя цели для сценария падения штурмовика Альянса | ? | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L66) |
| `gl_clear` | `0` | Очистка цветового буфера перед отрисовкой | — | [К](../src_main/cl_dll/view.cpp#L82) |
| `gunship_crashdist` | `4000` | Дистанция, учитываемая при выборе точки падения штурмовика | ? | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L57) |
| `gunship_hide_time` | `3` | Время до сброса серии выстрелов штурмовика | ? | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L56) |
| `hack_exhaustvolume` | `1` | Громкость выхлопа штурмовика | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L55) |
| `hack_flaretime` | `6` | Время, после которого штурмовик теряет интерес к сигнальному огню | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L52) |
| `hack_intakevolume` | `1` | Громкость воздухозаборника штурмовика | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L54) |
| `hack_rotorvolume` | `1` | Громкость ротора штурмовика | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L53) |
| `hidehud` | `0` | Битовая маска скрытых элементов HUD | — | [К](../src_main/cl_dll/hud.cpp#L179) |
| `hisound` | `1` | Режим повышенного качества звука | A | [Д](../src_main/engine/audio/private/snd_dma.cpp#L141) |
| `hl2_normspeed` | `190` | Обычная скорость игрока в HL2 | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L53) |
| `hl2_sprintspeed` | `320` | Скорость спринта в HL2 | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L54) |
| `hl2_walkspeed` | `100` | Скорость медленной ходьбы в HL2 | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L52) |
| `host_framerate` | `0` | Фиксированный шаг времени кадра. 0 отключает фиксацию, значения выше 1 задают частоту | — | [Д](../src_main/engine/host.cpp#L226) |
| `host_limitlocal` | `0` | Применение ограничений cl_cmdrate и cl_updaterate к локальному соединению | — | [Д](../src_main/engine/host.cpp#L225) |
| `host_map` | `""` | Имя карты локального сервера | — | [Д](../src_main/engine/host_cmd.cpp#L65) |
| `host_profile` | `0` | Профилирование основного цикла движка | — | [Д](../src_main/engine/host.cpp#L223) |
| `host_showcachemiss` | `0` | Сообщения о промахах клиентского и серверного кэша | — | [Д](../src_main/engine/host.cpp#L183) |
| `host_speeds` | `0` | Разбивка длительности кадра по этапам движка | — | [К](../src_main/cl_dll/vgui_measuretimepanel.cpp#L47), [С](../src_main/dlls/world.cpp#L40), [Д](../src_main/engine/host.cpp#L228) |
| `host_timescale` | `1.0` | Масштаб игрового времени. 1 соответствует обычной скорости | — | [Д](../src_main/engine/host.cpp#L227) |
| `hostname` | `Half-Life 2` | Отображаемое имя сервера | — | [Д](../src_main/engine/host_cmd.cpp#L64) |
| `hostport` | `0` | Порт сервера при отсутствии переопределения ip_hostport | — | [Д](../src_main/engine/net_ws.cpp#L65) |
| `hud_autoreloadscript` | `0` | Перечитывание сценария анимации HUD перед запуском | A | [К](../src_main/cl_dll/hud.cpp#L44) |
| `hud_deathnotice_time` | `6` | Время отображения сообщения о гибели | — | [К](../src_main/cl_dll/death.cpp#L93) |
| `hud_drawhistory_time` | `5` | Длительность показа истории подобранных предметов | — | [К](../src_main/cl_dll/weapon_selection.cpp#L26) |
| `hud_fastswitch` | `0` | Немедленная смена оружия при выборе слота или прокрутке | A | [К](../src_main/cl_dll/hl2_hud/hud_weaponselection.cpp#L24) |
| `hud_quickinfo` | `1` | Индикаторы здоровья и боезапаса у прицела | A | [К](../src_main/cl_dll/hl2_hud/hud_quickinfo.cpp#L29) |
| `hud_saytext_time` | `12` | Длительность показа сообщений чата | — | [К](../src_main/cl_dll/hud_chat.cpp#L34) |
| `hud_showemptyweaponslots` | `1` | Отображение пустых позиций в меню оружия | A | [К](../src_main/cl_dll/hl2_hud/hud_weaponselection.cpp#L26) |
| `hydra_bend_delta` | `50` | Максимальная коррекция изгиба сегмента гидры | A S | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L184) |
| `hydra_bend_tension` | `0.4` | Сила выпрямления изгиба гидры | A S | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L183) |
| `hydra_goal_delta` | `400` | Максимальный шаг сегмента гидры к цели | A S | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L187) |
| `hydra_goal_tension` | `0.5` | Сила притяжения гидры к цели | A S | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L186) |
| `hydra_length` | `100` | Длина гидры при расчёте целевой точки | A S | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L176) |
| `hydra_momentum` | `0.5` | Сохраняемая доля инерции сегментов гидры | A S | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L189) |
| `hydra_segment_length` | `30` | Целевая длина одного сегмента гидры | A S | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L179) |
| `hydra_slack` | `200` | Допуск провисания тела гидры | A S ? | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L177) |
| `hydra_test` | `1` | Тестовый режим движения гидры | A S ? | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L181) |
| `ip` | `localhost` | Локальный адрес для привязки сетевых сокетов | — | [Д](../src_main/engine/net_ws.cpp#L63) |
| `ip_clientport` | `0` | Явный IP-порт клиента, приоритетнее clientport | — | [Д](../src_main/engine/net_ws.cpp#L67) |
| `ip_hostport` | `0` | Явный IP-порт сервера, приоритетнее hostport | — | [Д](../src_main/engine/net_ws.cpp#L64) |
| `jeep_use_mortar` | `0` | Режим миномёта у джипа | — | [С](../src_main/dlls/hl2_dll/vehicle_jeep.cpp#L45) |
| `joyadvanced` | `0` | Расширенная настройка осей джойстика | — | [К](../src_main/cl_dll/in_joystick.cpp#L34) |
| `joyadvaxisr` | `0` | Назначение оси R в расширенном режиме джойстика | — | [К](../src_main/cl_dll/in_joystick.cpp#L38) |
| `joyadvaxisu` | `0` | Назначение оси U в расширенном режиме джойстика | — | [К](../src_main/cl_dll/in_joystick.cpp#L39) |
| `joyadvaxisv` | `0` | Назначение оси V в расширенном режиме джойстика | — | [К](../src_main/cl_dll/in_joystick.cpp#L40) |
| `joyadvaxisx` | `0` | Назначение оси X в расширенном режиме джойстика | — | [К](../src_main/cl_dll/in_joystick.cpp#L35) |
| `joyadvaxisy` | `0` | Назначение оси Y в расширенном режиме джойстика | — | [К](../src_main/cl_dll/in_joystick.cpp#L36) |
| `joyadvaxisz` | `0` | Назначение оси Z в расширенном режиме джойстика | — | [К](../src_main/cl_dll/in_joystick.cpp#L37) |
| `joyforwardsensitivity` | `-1` | Чувствительность джойстика для движения вперёд и назад | — | [К](../src_main/cl_dll/in_joystick.cpp#L45) |
| `joyforwardthreshold` | `0.15` | Мёртвая зона джойстика для движения вперёд и назад | — | [К](../src_main/cl_dll/in_joystick.cpp#L41) |
| `joyname` | `joystick` | Имя профиля джойстика | — | [К](../src_main/cl_dll/in_joystick.cpp#L33) |
| `joypitchsensitivity` | `1` | Чувствительность джойстика для наклона взгляда | — | [К](../src_main/cl_dll/in_joystick.cpp#L47) |
| `joypitchthreshold` | `0.15` | Мёртвая зона джойстика для наклона взгляда | — | [К](../src_main/cl_dll/in_joystick.cpp#L43) |
| `joysidesensitivity` | `-1` | Чувствительность джойстика для бокового движения | — | [К](../src_main/cl_dll/in_joystick.cpp#L46) |
| `joysidethreshold` | `0.15` | Мёртвая зона джойстика для бокового движения | — | [К](../src_main/cl_dll/in_joystick.cpp#L42) |
| `joystick` | `0` | Разрешение ввода с джойстика | A | [К](../src_main/cl_dll/in_main.cpp#L59) |
| `joywwhack1` | `0` | Поправка центра оси для джойстиков WingMan Warrior | — | [К](../src_main/cl_dll/in_joystick.cpp#L49) |
| `joywwhack2` | `0` | Нелинейная обработка поворота WingMan Warrior | — | [К](../src_main/cl_dll/in_joystick.cpp#L50) |
| `joyyawsensitivity` | `-1` | Чувствительность джойстика для горизонтального поворота | — | [К](../src_main/cl_dll/in_joystick.cpp#L48) |
| `joyyawthreshold` | `0.15` | Мёртвая зона джойстика для горизонтального поворота | — | [К](../src_main/cl_dll/in_joystick.cpp#L44) |
| `linearFrameBuffer` | `0` | Режим линейной обработки цвета в буфере кадра | — | [Д](../src_main/engine/matsys_interface.cpp#L117) |
| `lod_Enable` | `1` | Управление сменой детализации объектов func_lod | — | [К](../src_main/cl_dll/c_func_lod.cpp#L37) |
| `lod_TransitionDist` | `400` | Дистанция перехода между уровнями детализации func_lod | — | [К](../src_main/cl_dll/c_func_lod.cpp#L36) |
| `lookspring` | `0` | Автоматический возврат взгляда к горизонту | A | [К](../src_main/cl_dll/in_main.cpp#L57) |
| `lookstrafe` | `0` | Боковое движение мышью в режиме управления взглядом | A | [К](../src_main/cl_dll/in_main.cpp#L58) |
| `lservercfgfile` | `listenserver.cfg` | Файл конфигурации сервера, запущенного из клиента | — | [С](../src_main/dlls/game.cpp#L23) |

[К указателю](#указатель)

## Переменные M

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `m_filter` | `0` | Усреднение перемещения мыши за два кадра | A | [К](../src_main/cl_dll/in_mouse.cpp#L41) |
| `m_forward` | `1` | Множитель движения вперёд от мыши | A | [К](../src_main/cl_dll/in_mouse.cpp#L46) |
| `m_pitch` | `0.022` | Множитель вертикального поворота мышью | A | [К](../src_main/cl_dll/in_mouse.cpp#L39) |
| `m_side` | `0.8` | Множитель бокового перемещения мышью | A | [К](../src_main/cl_dll/in_mouse.cpp#L44) |
| `m_yaw` | `0.022` | Множитель горизонтального поворота мышью | A | [К](../src_main/cl_dll/in_mouse.cpp#L45) |
| `map_background_active` | `0` | Служебный признак загрузки фоновой карты меню | — | [Д](../src_main/engine/host_cmd.cpp#L57) |
| `map_noareas` | `0` | Игнорирование разделения карты на области видимости | — | [Д](../src_main/engine/cmodel.cpp#L80) |
| `mapcyclefile` | `mapcycle.txt` | Имя файла с последовательностью карт сервера | — | [С](../src_main/dlls/game.cpp#L21) |
| `mat_accelerate_adjust_exposure_down` | `3.0` | Ускорение уменьшения экспозиции при адаптации HDR | C | [К](../src_main/cl_dll/c_hdr_autoexposure.cpp#L21) |
| `mat_autoexposure_max` | `2` | Верхний предел автоматической экспозиции HDR | — | [К](../src_main/cl_dll/c_hdr_autoexposure.cpp#L19) |
| `mat_autoexposure_min` | `0.5` | Нижний предел автоматической экспозиции HDR | — | [К](../src_main/cl_dll/c_hdr_autoexposure.cpp#L18) |
| `mat_bilinear` | `0` | Билинейная фильтрация текстур | — | [Д](../src_main/engine/matsys_interface.cpp#L66) |
| `mat_bloom` | `1` | Свечение ярких участков HDR. Значения выше 1 используются для диагностики | — | [К](../src_main/cl_dll/view_scene.cpp#L87) |
| `mat_bloomscale` | `1.0` | Множитель интенсивности свечения | — | [Ш](../src_main/materialsystem/stdshaders/Bloom.cpp#L11) |
| `mat_bufferprimitives` | `1` | Буферизация графических примитивов | — | [Д](../src_main/engine/matsys_interface.cpp#L48) |
| `mat_bumpbasis` | `0` | Отображение касательного базиса для рельефного текстурирования | — | [Д](../src_main/engine/matsys_interface.cpp#L108) |
| `mat_bumpmap` | `1` | Применение карт рельефа | — | [Д](../src_main/engine/matsys_interface.cpp#L53) |
| `mat_camerarendertargetoverlaysize` | `128` | Размер отладочного изображения с камеры | ? | [К](../src_main/cl_dll/view_scene.cpp#L495) |
| `mat_clipz` | `1` | Отсечение геометрии плоскостью по высоте | Лок. | [К](../src_main/cl_dll/view_scene.cpp#L2450) |
| `mat_compressedtextures` | `1` | Использование сжатых текстур | A | [Д](../src_main/engine/matsys_interface.cpp#L56) |
| `mat_debug_autoexposure` | `0` | Диагностика автоматической экспозиции | C | [К](../src_main/cl_dll/c_hdr_autoexposure.cpp#L23) |
| `mat_depthbias_decal` | `-0.001f` | Постоянное смещение глубины декалей | — | [Д](../src_main/engine/matsys_interface.cpp#L83) |
| `mat_depthbias_normal` | `0.0f` | Базовое смещение глубины обычных поверхностей | — | [Д](../src_main/engine/matsys_interface.cpp#L84) |
| `mat_diffuse` | `1` | Отображение диффузной составляющей материала | — | [Д](../src_main/engine/matsys_interface.cpp#L55) |
| `mat_drawflat` | `0` | Однотонная заливка поверхностей | C | [Д](../src_main/engine/matsys_interface.cpp#L98) |
| `mat_drawwater` | `1` | Отрисовка материалов воды | — | [К](../src_main/cl_dll/view_scene.cpp#L82) |
| `mat_dynamic_tonemapping` | `1` | Автоматическая адаптация тонального отображения HDR | C | [К](../src_main/cl_dll/c_hdr_autoexposure.cpp#L17) |
| `mat_envmapsize` | `128` | Размер стороны текстуры окружения | — | [Д](../src_main/engine/matsys_interface.cpp#L110) |
| `mat_envmaptgasize` | `32.0` | Размер стороны снимка окружения в TGA | — | [Д](../src_main/engine/matsys_interface.cpp#L111) |
| `mat_fastnobump` | `0` | Упрощённое отключение рельефного текстурирования | — | [Д](../src_main/engine/matsys_interface.cpp#L85) |
| `mat_fillrate` | `0` | Визуализация нагрузки на заполнение пикселей | — | [Д](../src_main/engine/matsys_interface.cpp#L59) |
| `mat_filterlightmaps` | `1` | Фильтрация карт освещения | — | [Д](../src_main/engine/matsys_interface.cpp#L52) |
| `mat_filtertextures` | `1` | Фильтрация обычных текстур | — | [Д](../src_main/engine/matsys_interface.cpp#L49) |
| `mat_force_tonemap_scale` | `0` | Принудительный масштаб тонального отображения HDR. 0 возвращает управление автоматике | C | [К](../src_main/cl_dll/c_hdr_autoexposure.cpp#L22) |
| `mat_forceaniso` | `0` | Запрошенная степень анизотропной фильтрации. Значение выше 1 перекрывает -vkaniso | — | [Д](../src_main/engine/matsys_interface.cpp#L64) |
| `mat_forcedynamic` | `0` | Принудительное использование динамической геометрии | — | [Д](../src_main/engine/gl_rsurf.cpp#L134) |
| `mat_forcehardwaresync` | `1` | Принудительная синхронизация с графическим устройством | — | [Д](../src_main/engine/matsys_interface.cpp#L122) |
| `mat_framebuffercopyoverlaysize` | `128` | Размер отладочной копии кадра на экране | — | [К](../src_main/cl_dll/view_scene.cpp#L536) |
| `mat_fullbright` | `0` | Полная яркость материалов без обычного затенения | C | [К](../src_main/cl_dll/c_rope.cpp#L74), [К](../src_main/cl_dll/detailobjectsystem.cpp#L85), [Д](../src_main/engine/matsys_interface.cpp#L99) |
| `mat_hdr_manual_tonemap_rate` | `1.0` | Скорость адаптации HDR, когда её не задаёт контроллер карты | — | [К](../src_main/cl_dll/c_hdr_autoexposure.cpp#L20) |
| `mat_hdr_tonemapscale` | `1.0` | Текущий коэффициент тонального отображения HDR | C | [Ш](../src_main/materialsystem/stdshaders/lightmappedgeneric_HDR.cpp#L16) |
| `mat_hsv` | `0` | Отладочная обработка изображения в HSV при уровне DirectX от 90 | — | [К](../src_main/cl_dll/view_scene.cpp#L83) |
| `mat_leafvis` | `0` | Визуализация границ листьев BSP | — | [Д](../src_main/engine/matsys_interface.cpp#L109) |
| `mat_levelflush` | `1` | Очистка ресурсов материалов при смене уровня | — | [Д](../src_main/engine/matsys_interface.cpp#L112) |
| `mat_lightmapsonly` | `0` | Отображение карт освещения без базовых текстур | — | [Д](../src_main/engine/matsys_interface.cpp#L106) |
| `mat_loadtextures` | `1` | Загрузка текстур системой материалов | — | [Д](../src_main/engine/modelloader.cpp#L62) |
| `mat_luxels` | `0` | Сетка элементов карты освещения | — | [Д](../src_main/engine/matsys_interface.cpp#L104) |
| `mat_maxframelatency` | `1` | Ограничение количества кадров в очереди рендера | — | [Д](../src_main/engine/matsys_interface.cpp#L62) |
| `mat_measurefillrate` | `0` | Измерение нагрузки на заполнение пикселей | — | [Д](../src_main/engine/matsys_interface.cpp#L58) |
| `mat_mipmaptextures` | `1` | Использование уменьшенных копий текстур | — | [Д](../src_main/engine/matsys_interface.cpp#L50) |
| `mat_norendering` | `0` | Подавление отрисовки системой материалов | — | [Д](../src_main/engine/matsys_interface.cpp#L86) |
| `mat_normalmaps` | `0` | Показ карт нормалей вместо обычной окраски | — | [Д](../src_main/engine/matsys_interface.cpp#L60) |
| `mat_normals` | `0` | Визуализация нормалей вершин | — | [Д](../src_main/engine/matsys_interface.cpp#L107) |
| `mat_numtextureunits` | `0` | Число текстурных блоков. 0 оставляет выбор драйверу | — | [Д](../src_main/engine/matsys_interface.cpp#L120) |
| `mat_overbright` | `2` | Коэффициент усиления яркости освещения | — | [Д](../src_main/engine/matsys_interface.cpp#L102) |
| `mat_phong_debug` | `0` | Журнал отрисовки Phong и локальных источников света в DX9 | — | [Ш](../src_main/materialsystem/stdshaders/BaseVSShader.cpp#L1345) |
| `mat_picmip` | `0` | Число пропускаемых верхних уровней детализации текстур. 0 сохраняет исходное разрешение | — | [Д](../src_main/engine/gl_draw.cpp#L13), [М](../src_main/materialsystem/matrendertexture.cpp#L81) |
| `mat_polyoffset` | `4` | Смещение полигонов для устранения мерцания перекрывающихся поверхностей | A | [Д](../src_main/engine/matsys_interface.cpp#L101) |
| `mat_proxy` | `0` | Тестовый режим прокси материалов | — | [Д](../src_main/engine/matsys_interface.cpp#L78) |
| `mat_reversedepth` | `0` | Инвертированный порядок глубины | — | [Д](../src_main/engine/matsys_interface.cpp#L100) |
| `mat_shadowstate` | `1` | Управление сохранёнными состояниями шейдеров | ? | [Д](../src_main/engine/matsys_interface.cpp#L47) |
| `mat_showbadnormals` | `0` | Подсветка некорректных значений в картах нормалей | — | [Д](../src_main/engine/matsys_interface.cpp#L63) |
| `mat_showcamerarendertarget` | `0` | Показ текстуры, в которую рисует камера | — | [К](../src_main/cl_dll/view_scene.cpp#L76) |
| `mat_showframebuffertexture` | `0` | Показ копии буфера кадра | — | [К](../src_main/cl_dll/view_scene.cpp#L72) |
| `mat_showlightmappage` | `-1` | Номер страницы карт освещения для просмотра | — | [Д](../src_main/engine/matsys_interface.cpp#L105) |
| `mat_showlowresimage` | `0` | Показ низкодетализированного изображения текстуры | — | [Д](../src_main/engine/matsys_interface.cpp#L61) |
| `mat_showmiplevels` | `0` | Визуализация уровней детализации текстур | — | [Д](../src_main/engine/matsys_interface.cpp#L51) |
| `mat_showwatertextures` | `0` | Показ вспомогательных текстур воды | — | [К](../src_main/cl_dll/view_scene.cpp#L75) |
| `mat_slopescaledepthbias_decal` | `-1.0f` | Смещение глубины декалей в зависимости от наклона | — | [Д](../src_main/engine/matsys_interface.cpp#L81) |
| `mat_slopescaledepthbias_normal` | `0.0f` | Смещение глубины обычных поверхностей в зависимости от наклона | — | [Д](../src_main/engine/matsys_interface.cpp#L82) |
| `mat_softwarelighting` | `0` | Программный расчёт освещения | — | [Д](../src_main/engine/matsys_interface.cpp#L57) |
| `mat_softwareskin` | `0` | Деформация вершин по костям на CPU | — | [Д](../src_main/engine/l_studio.cpp#L351) |
| `mat_specular` | `1` | Отрисовка зеркальной составляющей материалов | — | [Д](../src_main/engine/matsys_interface.cpp#L54) |
| `mat_stub` | `0` | Подмена системы материалов заглушкой для замеров | — | [К](../src_main/cl_dll/mat_stub.cpp#L13) |
| `mat_surfaceid` | `0` | Отладочный вывод идентификаторов поверхностей | — | [Д](../src_main/engine/gl_rsurf.cpp#L989) |
| `mat_surfacemat` | `0` | Показ названий материалов поверхностей | — | [Д](../src_main/engine/gl_rsurf.cpp#L990) |
| `mat_trilinear` | `0` | Трилинейная фильтрация текстур | — | [Д](../src_main/engine/matsys_interface.cpp#L65) |
| `mat_viewportscale` | `1.0` (≤ 1) | Масштаб области отрисовки для отладки | — | [Д](../src_main/engine/gl_rmain.cpp#L347) |
| `mat_volumeclouds_debug` | `0` | Вывод используемых текстур облаков и времени их анимации | — | [Ш](../src_main/materialsystem/stdshaders/volume_clouds.cpp#L9) |
| `mat_wateroverlaysize` | `128` | Размер отладочного изображения текстур воды | — | [К](../src_main/cl_dll/view_scene.cpp#L420) |
| `mat_wireframe` | `0` | Каркасное отображение геометрии | C | [К](../src_main/cl_dll/view_scene.cpp#L97), [Д](../src_main/engine/matsys_interface.cpp#L103) |
| `mat_wvt_Micros` | `1` | Микротекстуры шейдера WorldVertexTransition | Debug | [Ш](../src_main/materialsystem/stdshaders/worldvertextransition.cpp#L20) |
| `mat_wvt_Texture1` | `1` | Первый слой текстуры WorldVertexTransition | Debug | [Ш](../src_main/materialsystem/stdshaders/worldvertextransition.cpp#L18) |
| `mat_wvt_Texture2` | `1` | Второй слой текстуры WorldVertexTransition | Debug | [Ш](../src_main/materialsystem/stdshaders/worldvertextransition.cpp#L19) |
| `mat_yuv` | `0` | Отладочная обработка изображения в YUV при уровне DirectX от 80 | — | [К](../src_main/cl_dll/view_scene.cpp#L84) |
| `measure_resort` | `1.0` | Интервал пересортировки секций профилировщика | — | [Д+К+С](../src_main/public/measure_section.cpp#L30) |
| `mem_dbgfile` | `.\mem.txt` | Путь к файлу отладочного отчёта о памяти | — | [Д](../src_main/engine/zone.cpp#L36) |
| `mem_dumpstats` | `0` | Вывод текущего и пикового расхода памяти в конце кадра. 2 включает постоянный вывод | — | [Д](../src_main/engine/host.cpp#L184) |
| `metropolice_move_and_melee` | `1` | Удары сотрудника метрополиции на ходу | — | [С](../src_main/dlls/hl2_dll/npc_metropolice.cpp#L34) |
| `mod_load_anims_async` | `0` | Асинхронное чтение внешних блоков анимации в MDLCache | — | [Д](../src_main/datacache/mdlcache.cpp#L88) |
| `mod_load_mesh_async` | `0` | Асинхронная загрузка VTX и VVD в MDLCache | — | [Д](../src_main/datacache/mdlcache.cpp#L87) |
| `mod_load_vcollide_async` | `0` | Асинхронное чтение PHY для запросов без требования немедленного результата | — | [Д](../src_main/datacache/mdlcache.cpp#L89) |
| `mod_lock_mdls_on_load` | `0` | Закрепление заголовков MDL в кэше при загрузке карты | — | [Д](../src_main/datacache/mdlcache.cpp#L90) |
| `mod_trace_load` | `0` | Вывод имён моделей при освобождении заголовков MDL и данных VVD | — | [Д](../src_main/datacache/mdlcache.cpp#L91) |
| `model` | `""` | Имя модели игрока | A U | [Д](../src_main/engine/cl_main.cpp#L118) |
| `monk_headshot_freq` | `2` | Частота прицеливания отца Григория в голову | — | [С](../src_main/dlls/hl2_dll/npc_monk.cpp#L21) |
| `mortar_visualize` | `0` | Визуализация работы миномёта | — | [С](../src_main/dlls/hl2_dll/func_tank.cpp#L41) |
| `mp_allowNPCs` | `1` | Разрешение NPC в многопользовательских правилах | S | [С](../src_main/dlls/game.cpp#L40) |
| `mp_autocrosshair` | `1` | Автоматическое управление прицелом | S | [С](../src_main/dlls/game.cpp#L35) |
| `mp_deadspecmode` | `0` | Ограничения режима наблюдения для погибших игроков | R | [К+С](../src_main/game_shared/gamevars_shared.cpp#L11) |
| `mp_decals` | `300` | Лимит декалей в сетевой игре | A | [Д](../src_main/engine/matsys_interface.cpp#L93) |
| `mp_defaultteam` | `0` | Автоматическое назначение команды по умолчанию | — | [С](../src_main/dlls/game.cpp#L39) |
| `mp_falldamage` | `0` | Режим урона от падения | S | [С](../src_main/dlls/game.cpp#L30) |
| `mp_flashlight` | `0` | Разрешение использовать фонарик | S | [С](../src_main/dlls/game.cpp#L34) |
| `mp_footsteps` | `1` | Звуки шагов в сетевой игре | S | [С](../src_main/dlls/game.cpp#L33) |
| `mp_forcerespawn` | `1` | Принудительное возрождение игроков | S | [С](../src_main/dlls/game.cpp#L32) |
| `mp_fraglimit` | `0` | Лимит убийств для завершения матча | S | [С](../src_main/dlls/game.cpp#L27) |
| `mp_friendlyfire` | `0` | Урон по участникам своей команды | S | [С](../src_main/dlls/game.cpp#L29) |
| `mp_logecho` | `1` | Вывод сведений об убийствах в консоль | S ? | [Д](../src_main/engine/host.cpp#L230) |
| `mp_logfile` | `1` | Запись сведений об убийствах в журнал сервера | S ? | [Д](../src_main/engine/host.cpp#L229) |
| `mp_teamlist` | `hgrunt;scientist` | Список команд для командной игры | S | [С](../src_main/dlls/game.cpp#L37) |
| `mp_teamoverride` | `1` | Разрешение карте переопределять список команд | — | [С](../src_main/dlls/game.cpp#L38) |
| `mp_teamplay` | `0` | Командный режим игры | S | [С](../src_main/dlls/game.cpp#L26) |
| `mp_timelimit` | `0` | Ограничение времени матча | S | [С](../src_main/dlls/game.cpp#L28) |
| `mp_weaponstay` | `0` | Сохранение оружия на месте после подбора | S | [С](../src_main/dlls/game.cpp#L31) |
| `muzzleflash_light` | `1` | Динамическая подсветка при выстреле | A | [К](../src_main/cl_dll/fx.cpp#L38) |

[К указателю](#указатель)

## Переменные N-P

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `name` | `unnamed` | Отображаемое имя игрока | A U T | [Д](../src_main/engine/cl_main.cpp#L115) |
| `net_address` | `""` | Текущий сетевой адрес | — | [Д](../src_main/engine/net_ws.cpp#L62) |
| `net_blocksize` | `1024` (16…1400) | Размер блока при фрагментации передаваемых файлов | — | [Д](../src_main/engine/net_chan.cpp#L1074) |
| `net_chokeloop` | `0` | Ограничение пропускной способности локального соединения | — | [Д](../src_main/engine/net_chan.cpp#L46) |
| `net_drawslider` | `0` | Индикатор завершения подключения | — | [Д](../src_main/engine/net_chan.cpp#L45) |
| `net_graph` | `0` | Отображение графика сетевого обмена | — | [К](../src_main/cl_dll/vgui_netgraphpanel.cpp#L37) |
| `net_graphheight` | `64` | Высота сетевого графика | — | [К](../src_main/cl_dll/vgui_netgraphpanel.cpp#L42) |
| `net_graphpos` | `1` | Положение сетевого графика на экране | A | [К](../src_main/cl_dll/vgui_netgraphpanel.cpp#L40) |
| `net_graphsolid` | `1` | Сплошная отрисовка сетевого графика | A | [К](../src_main/cl_dll/vgui_netgraphpanel.cpp#L41) |
| `net_graphwidth` | `192` | Ширина сетевого графика | A | [К](../src_main/cl_dll/vgui_netgraphpanel.cpp#L38) |
| `net_scale` | `5` | Масштаб объёма данных на графике | A | [К](../src_main/cl_dll/vgui_netgraphpanel.cpp#L39) |
| `net_showdrop` | `0` | Сообщения о потерянных пакетах | — | [Д](../src_main/engine/net_chan.cpp#L44) |
| `net_showpackets` | `0` | Сводка по пакетам в консоли | — | [Д](../src_main/engine/net_chan.cpp#L43) |
| `net_synctags` | `0` | Метки потока для поиска расхождений клиента и сервера | — | [Д](../src_main/engine/net_synctags.cpp#L14) |
| `next` | `0` | Переход на один кадр при singlestep 1 | — | [Д](../src_main/engine/host.cpp#L181) |
| `npc_citizen_auto_player_squad` | `1` | Автоматическое присоединение граждан к отряду игрока | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L38) |
| `npc_citizen_dont_precache_all` | `0` | Отключает предварительную загрузку всех вариантов граждан | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L230) |
| `npc_create_equipment` | `""` | Оружие или снаряжение для команды npc_create | — | [С](../src_main/dlls/ai_concommands.cpp#L286) |
| `npc_go_do_run` | `1` | Бег при выполнении команды npc_go | — | [С](../src_main/dlls/ai_concommands.cpp#L493) |
| `npc_strider_height_adj` | `0` | Поправка высоты страйдера | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L55) |
| `npc_strider_shake_ropes_magnitude` | `150` | Сила колебаний верёвок от страйдера | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L59) |
| `npc_strider_shake_ropes_radius` | `1200` | Радиус раскачивания верёвок страйдером | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L58) |
| `npc_vphysics` | `0` | Взаимодействие NPC с VPhysics | — | [С](../src_main/dlls/physics_main.cpp#L35) |
| `particle_simulateoverflow` | `0` | Имитация переполнения системы частиц через случайный отказ в создании | — | [К](../src_main/cl_dll/particlemgr.cpp#L30) |
| `password` | `""` | Пароль клиента для входа на защищённый сервер | U | [Д](../src_main/engine/cl_main.cpp#L114) |
| `pausable` | `1` | Разрешение приостанавливать игру | S | [Д](../src_main/engine/host.cpp#L240) |
| `perf_depthcomplexity` | `5.0` | Порог сложности сцены по числу перекрытий пикселя | — | [Д](../src_main/engine/matsys_interface.cpp#L73) |
| `perf_disptoworldtriratio` | `4.0` | Порог отношения треугольников рельефа к геометрии мира | — | [Д](../src_main/engine/displaystats.cpp#L39) |
| `perf_maxeffectivetrispreframe` | `200000` | Контрольный предел эффективного числа треугольников за кадр | — | [Д](../src_main/engine/displaystats.cpp#L41) |
| `perf_maxhiendmodeltris` | `75000` | Порог числа треугольников моделей для высокого качества | — | [Д](../src_main/engine/displaystats.cpp#L32) |
| `perf_maxlightmapmemory` | `6` | Порог расхода памяти картами освещения | — | [Д](../src_main/engine/matsys_interface.cpp#L75) |
| `perf_maxmisctris` | `1500` | Порог числа треугольников прочей геометрии | — | [Д](../src_main/engine/displaystats.cpp#L35) |
| `perf_maxmodelmemory` | `16` | Порог расхода памяти моделями | — | [Д](../src_main/engine/matsys_interface.cpp#L76) |
| `perf_maxtexturememory` | `90` | Порог расхода памяти текстурами | — | [Д](../src_main/engine/matsys_interface.cpp#L74) |
| `perf_maxworldtris` | `4000` | Порог числа треугольников геометрии мира | — | [Д](../src_main/engine/displaystats.cpp#L34) |
| `perf_newtexturememory` | `1` | Порог расхода памяти новыми текстурами | — | [Д](../src_main/engine/matsys_interface.cpp#L77) |
| `perf_scenetexhiend` | `3` | Бюджет текстур сцены для мощных систем | — | [Д](../src_main/engine/matsys_interface.cpp#L71) |
| `perf_scenetexlowend` | `2` | Бюджет текстур сцены для слабых систем | ? | [Д](../src_main/engine/matsys_interface.cpp#L72) |
| `perf_warninglevel` | `0.8` | Доля бюджета, при которой выводится предупреждение о производительности | — | [Д](../src_main/engine/displaystats.cpp#L40) |
| `perf_worldtexhiend` | `15` | Бюджет текстур мира для мощных систем | — | [Д](../src_main/engine/matsys_interface.cpp#L69) |
| `perf_worldtexlowend` | `4` | Бюджет текстур мира для слабых систем | ? | [Д](../src_main/engine/matsys_interface.cpp#L70) |
| `phonemedelay` | `0` | Временной сдвиг фонем при синхронизации губ | A | [К](../src_main/cl_dll/c_baseflex.cpp#L93) |
| `phonemefilter` | `0.08` | Интервал сглаживания фонем | A | [К](../src_main/cl_dll/c_baseflex.cpp#L94) |
| `phys_dontprintint` | `1` | Подавление сообщений о каждом взаимном проникновении тел | — | [С](../src_main/dlls/physics.cpp#L550) |
| `phys_gunforce` | `5e5` | Сила воздействия физической пушки physgun | — | [С](../src_main/dlls/physgun.cpp#L25) |
| `phys_gunglueradius` | `128` | Радиус склеивания объектов физической пушкой | — | [С](../src_main/dlls/physgun.cpp#L27) |
| `phys_gunmass` | `200` | Предел массы для физической пушки | — | [С](../src_main/dlls/physgun.cpp#L23) |
| `phys_guntorque` | `100` | Вращающий момент физической пушки | — | [С](../src_main/dlls/physgun.cpp#L26) |
| `phys_gunvel` | `400` | Скорость перемещения объектов физической пушкой | — | [С](../src_main/dlls/physgun.cpp#L24) |
| `phys_impactforcescale` | `1.0` | Множитель силы физического удара | — | [С](../src_main/dlls/basecombatcharacter.cpp#L1834) |
| `phys_penetration_error_time` | `10` | Длительность показа ошибок взаимного проникновения тел | — | [С](../src_main/dlls/physics.cpp#L551) |
| `phys_pushscale` | `1` | Множитель толчка от урона | R | [К+С](../src_main/game_shared/takedamageinfo.cpp#L12) |
| `phys_rolling_drag` | `1` | Сопротивление качению | R | [К+С](../src_main/game_shared/physics_shared.cpp#L71) |
| `phys_speeds` | `0` | Статистика времени расчёта физики | — | [С](../src_main/dlls/physics.cpp#L49) |
| `phys_timescale` | `1` | Масштаб времени физической симуляции | — | [С](../src_main/dlls/physics.cpp#L48) |
| `phys_upimpactforcescale` | `0.5` | Множитель вертикальной составляющей удара | — | [С](../src_main/dlls/basecombatcharacter.cpp#L1835) |
| `physcannon_ball_cone` | `0.997` | Порог совпадения направления для приоритетного захвата энергетического шара | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L898) |
| `physcannon_chargetime` | `2` | Время зарядки гравипушки | ? | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L41) |
| `physcannon_cone` | `0.97` | Порог совпадения направления при выборе объекта гравипушкой | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L893) |
| `physcannon_maxforce` | `1500` | Максимальная сила броска гравипушкой | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L38) |
| `physcannon_maxmass` | `250` | Максимальная масса поднимаемого объекта | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L39) |
| `physcannon_mega_pullforce` | `8000` | Сила притяжения усиленной гравипушки | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L671) |
| `physcannon_mega_tracelength` | `850` | Дальность захвата усиленной гравипушки | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L670) |
| `physcannon_minforce` | `1000` | Минимальная сила броска гравипушкой | ? | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L37) |
| `physcannon_pullforce` | `4000` | Сила притяжения обычной гравипушки | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L42) |
| `physcannon_punt_cone` | `0.997` | Порог точности прицеливания для отталкивания объекта | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L894) |
| `physcannon_tracelength` | `250` | Дальность захвата обычной гравипушки | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L40) |
| `player_old_armor` | `0` | Старая схема поглощения урона бронёй | — | [С](../src_main/dlls/player.cpp#L787) |
| `player_showpredictedposition` | `0` | Отображение прогнозируемой позиции игрока | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L56) |
| `player_showpredictedposition_timestep` | `1.0` | Интервал прогноза позиции игрока | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L57) |
| `player_squad_autosummon_move_tolerance` | `20` | Допуск перемещения при автоматическом отзыве отряда | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L36) |
| `player_squad_autosummon_player_tolerance` | `10` | Допуск смещения игрока для отзыва отряда | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L37) |
| `player_squad_autosummon_time` | `5` | Задержка автоматического отзыва отряда | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L35) |
| `player_squad_autosummon_time_after_combat` | `8` | Задержка отзыва отряда после боя | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L38) |
| `player_squad_double_tap_time` | `0.25` | Интервал распознавания двойного нажатия команды отряду | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L39) |
| `player_squad_transient_commands` | `1` | Временное действие приказов отряду | R | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L40) |
| `player_throwforce` | `1000` | Сила броска предмета игроком | — | [С](../src_main/dlls/hl2_dll/weapon_physcannon.cpp#L35) |
| `port` | `27015` | Резервный порт сервера, когда ip_hostport и hostport равны нулю | — | [Д](../src_main/engine/net_ws.cpp#L66) |
| `pref_modelscalabilityfactor` | `6` | Коэффициент масштабирования оценки сложности моделей | — | [Д](../src_main/engine/displaystats.cpp#L33) |
| `pwatchent` | `-1` | Индекс сущности для слежения за изменениями предсказания | — | [К](../src_main/game_shared/predictioncopy.cpp#L1301) |
| `pwatchvar` | `""` | Имя отслеживаемой переменной предсказания | — | [К](../src_main/game_shared/predictioncopy.cpp#L1302) |

[К указателю](#указатель)

## Переменные R

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `r_3dsky` | `1` | Отрисовка трёхмерного неба | — | [К](../src_main/cl_dll/view_scene.cpp#L69) |
| `r_anamorphic` | `0` | Режим изменения пропорций изображения | A | [К](../src_main/cl_dll/view.cpp#L677), [Д](../src_main/engine/gl_rmain.cpp#L703) |
| `r_avglight` | `1` | Усреднение освещения для кэша света | — | [Д](../src_main/engine/lightcache.cpp#L151) |
| `r_avglightmap` | `0` | Использование среднего цвета карты освещения | — | [Д](../src_main/engine/gl_lightmap.cpp#L35) |
| `r_ClipAreaPortals` | `1` | Отсечение невидимых областей через порталы | — | [Д](../src_main/engine/r_areaportal.cpp#L19) |
| `r_colorstaticprops` | `0` | Отладочная раскраска статических объектов | — | [Д](../src_main/engine/staticpropmgr.cpp#L50) |
| `r_debugcheapwater` | `0` | Диагностика перехода к упрощённой воде | — | [К](../src_main/cl_dll/view_scene.cpp#L1981) |
| `r_decals` | `4096` | Лимит декалей в мире | — | [Д](../src_main/engine/matsys_interface.cpp#L92) |
| `r_DispBuildable` | `0` | Подсветка участков рельефа, пригодных для строительства | — | [Д](../src_main/engine/disp_defs.cpp#L50) |
| `r_DispDrawAxes` | `0` | Показ локальных осей поверхностей рельефа | ? | [Д](../src_main/engine/disp.cpp#L51) |
| `r_DispEnableLOD` | `0` | Автоматическая детализация рельефа | — | [Д](../src_main/engine/disp_defs.cpp#L41) |
| `r_DispFullRadius` | `400` | Радиус максимальной детализации рельефа | — | [Д](../src_main/engine/disp_defs.cpp#L37) |
| `r_DispLockLOD` | `0` | Фиксация текущей детализации рельефа | — | [Д](../src_main/engine/disp_defs.cpp#L40) |
| `r_DispRadius` | `500` | Радиус расчёта детализации рельефа | — | [Д](../src_main/engine/disp_defs.cpp#L38) |
| `r_DispSetLOD` | `0` | Принудительный уровень детализации рельефа | — | [Д](../src_main/engine/disp.cpp#L52) |
| `r_DispTolerance` | `5` | Допустимая погрешность при упрощении рельефа | — | [Д](../src_main/engine/disp_defs.cpp#L39) |
| `r_DispUpdateAll` | `0` | Обновление всех участков рельефа | — | [Д](../src_main/engine/disp_defs.cpp#L36) |
| `r_DispUseStaticMeshes` | `1` | Статические сетки рельефа вместо временных | — | [Д](../src_main/engine/disp_defs.cpp#L51) |
| `r_DispWalkable` | `0` | Подсветка проходимых участков рельефа | — | [Д](../src_main/engine/disp_defs.cpp#L49) |
| `r_DoCovertTransitions` | `1` | Внутреннее разрешение малозаметных переходов между уровнями детализации | N | [К](../src_main/cl_dll/view_scene.cpp#L91) |
| `r_DrawBeams` | `1` | Отрисовка лучей | — | [К](../src_main/cl_dll/beamdraw.cpp#L16) |
| `r_drawbrushmodels` | `1` | Отрисовка брашевых моделей | — | [Д](../src_main/engine/gl_rsurf.cpp#L138) |
| `r_drawdecals` | `1` | Отрисовка декалей | — | [Д](../src_main/engine/gl_rsurf.cpp#L137) |
| `r_DrawDetailProps` | `1` | Отрисовка мелких объектов окружения | — | [К](../src_main/cl_dll/view_scene.cpp#L372) |
| `r_DrawDisp` | `1` | Отрисовка поверхностей рельефа | — | [Д](../src_main/engine/disp_defs.cpp#L47) |
| `r_drawentities` | `1` | Отрисовка игровых сущностей | — | [Д](../src_main/engine/l_studio.cpp#L355) |
| `r_drawfullskybox` | `1` | Отрисовка всех граней неба | — | [Д](../src_main/engine/gl_warp.cpp#L17) |
| `r_drawleaf` | `-1` | Выбор листа BSP для отрисовки | — | [Д](../src_main/engine/gl_rsurf.cpp#L135) |
| `r_drawlights` | `0` | Визуализация источников света | — | [Д](../src_main/engine/gl_drawlights.cpp#L27) |
| `r_drawmodelstatsoverlay` | `0` | Статистика моделей поверх изображения | — | [Д](../src_main/engine/l_studio.cpp#L98) |
| `r_drawmodelstatsoverlaydistance` | `0` | Дальность показа статистики моделей | — | [Д](../src_main/engine/l_studio.cpp#L99) |
| `r_drawmrmmodels` | `1` | Отрисовка моделей с несколькими уровнями детализации | — | [К](../src_main/cl_dll/c_baseanimating.cpp#L69) |
| `r_drawopaquerenderables` | `1` | Отрисовка непрозрачных объектов | — | [К](../src_main/cl_dll/view_scene.cpp#L80) |
| `r_drawopaqueworld` | `1` | Отрисовка непрозрачной геометрии мира | — | [К](../src_main/cl_dll/view_scene.cpp#L78) |
| `r_DrawParticles` | `1` | Отрисовка частиц | — | [К](../src_main/cl_dll/particlemgr.cpp#L29) |
| `r_DrawPortals` | `0` | Отрисовка порталов между областями для отладки | — | [Д](../src_main/engine/r_areaportal.cpp#L20) |
| `r_drawropes` | `1` | Отрисовка верёвок | — | [К](../src_main/cl_dll/c_rope.cpp#L76) |
| `r_drawskybox` | `1` | Отрисовка небесного куба | — | [Д](../src_main/engine/gl_warp.cpp#L16) |
| `r_DrawSpecificStaticProp` | `-1` | Выбор отдельной статической модели по индексу | — | [Д](../src_main/engine/staticpropmgr.cpp#L48) |
| `r_drawsprites` | `1` | Отрисовка спрайтов | — | [К](../src_main/cl_dll/c_sprite.cpp#L20) |
| `r_drawstaticprops` | `1` | Отрисовка статических объектов | — | [Д](../src_main/engine/staticpropmgr.cpp#L49) |
| `r_drawtranslucentrenderables` | `1` | Отрисовка полупрозрачных объектов | — | [К](../src_main/cl_dll/view_scene.cpp#L79) |
| `r_drawtranslucentworld` | `1` | Отрисовка полупрозрачных поверхностей мира | — | [К](../src_main/cl_dll/view_scene.cpp#L64), [Д](../src_main/engine/gl_rsurf.cpp#L133) |
| `r_drawvehicles` | `1` | Отрисовка транспорта | — | [К](../src_main/cl_dll/c_baseanimating.cpp#L70) |
| `r_drawvgui` | `1` | Отрисовка панелей VGUI | Лок. | [Д](../src_main/engine/vgui_int.cpp#L662) |
| `r_drawviewmodel` | `1` | Отрисовка оружия от первого лица | — | [К](../src_main/cl_dll/view_scene.cpp#L68) |
| `r_drawwatersurface` | `1` | Отрисовка поверхности воды | Лок. | [К](../src_main/cl_dll/view_scene.cpp#L662) |
| `r_drawworld` | `1` | Отрисовка геометрии мира | — | [Д](../src_main/engine/gl_rsurf.cpp#L136) |
| `r_dynamic` | `1` | Динамическое освещение | — | [Д](../src_main/engine/matsys_interface.cpp#L96) |
| `r_eyegloss` | `1` | Блеск поверхности глаз | A | [Д](../src_main/engine/l_studio.cpp#L345) |
| `r_eyemove` | `1` | Движение глаз модели | A | [Д](../src_main/engine/l_studio.cpp#L346) |
| `r_eyes` | `1` | Отрисовка глаз | — | [Д](../src_main/engine/l_studio.cpp#L357) |
| `r_eyeshift_x` | `0` | Смещение глаз вдоль оси X | A | [Д](../src_main/engine/l_studio.cpp#L347) |
| `r_eyeshift_y` | `0` | Смещение глаз вдоль оси Y | A | [Д](../src_main/engine/l_studio.cpp#L348) |
| `r_eyeshift_z` | `0` | Смещение глаз вдоль оси Z | A | [Д](../src_main/engine/l_studio.cpp#L349) |
| `r_eyesize` | `0` | Поправка размера текстуры радужки | A | [Д](../src_main/engine/l_studio.cpp#L350) |
| `r_FadePhysProps` | `1` | Плавное исчезновение физических объектов вдали | Debug | [К](../src_main/cl_dll/c_physicsprop.cpp#L25) |
| `r_farz` | `-1` | Дальняя плоскость отсечения. −1 использует параметры тумана карты | — | [К](../src_main/cl_dll/view.cpp#L84) |
| `r_fastzreject` | `-1` | Быстрое отбрасывание закрытых пикселей по глубине | — | [Д](../src_main/engine/gl_rsurf.cpp#L141) |
| `r_flex` | `1` | Мимическая деформация моделей | — | [Д](../src_main/engine/l_studio.cpp#L356) |
| `r_ForceRestore` | `0` | Однократный запрос восстановления ресурсов системы материалов | — | [Д](../src_main/engine/host.cpp#L241) |
| `r_ForceWaterLeaf` | `1` | Учёт подводного листа BSP при расчёте видимости воды | — | [К](../src_main/cl_dll/view_scene.cpp#L52) |
| `r_frustumcullworld` | `1` | Отсечение геометрии мира за пределами обзора | — | [Д](../src_main/engine/gl_rsurf.cpp#L1790) |
| `r_fullcull` | `0` | Полная проверка габаритов по плоскостям видимости | — | [Д](../src_main/engine/l_studio.cpp#L861) |
| `r_JeepViewBlendTo` | `1` | Плавное выравнивание камеры джипа | C | [К](../src_main/cl_dll/hl2_dll/c_vehicle_jeep.cpp#L10) |
| `r_JeepViewBlendToScale` | `0.03` | Коэффициент выравнивания камеры джипа | C | [К](../src_main/cl_dll/hl2_dll/c_vehicle_jeep.cpp#L11) |
| `r_JeepViewBlendToTime` | `1.5` | Время перехода камеры джипа | C | [К](../src_main/cl_dll/hl2_dll/c_vehicle_jeep.cpp#L12) |
| `r_JeepViewDampenDamp` | `1.0` | Затухание колебаний камеры джипа | C | [К](../src_main/cl_dll/hl2_dll/c_vehicle_jeep.cpp#L15) |
| `r_JeepViewDampenFreq` | `7.0` | Частота колебаний камеры джипа | C | [К](../src_main/cl_dll/hl2_dll/c_vehicle_jeep.cpp#L14) |
| `r_JeepViewZHeight` | `10.0` | Вертикальное смещение камеры джипа | C | [К](../src_main/cl_dll/hl2_dll/c_vehicle_jeep.cpp#L16) |
| `r_lightdebug` | `0` | Диагностика освещения | — | [Д](../src_main/engine/lightcache.cpp#L152) |
| `r_lightinterp` | `5` | Скорость интерполяции света. 0 отключает сглаживание | — | [Д](../src_main/engine/l_studio.cpp#L100) |
| `r_lightmap` | `-1` | Выбор отдельного слоя карты освещения | — | [Д](../src_main/engine/matsys_interface.cpp#L94) |
| `r_lightmapcolorscale` | `1` | Масштаб цвета карт освещения | — | [Д](../src_main/engine/matsys_interface.cpp#L91) |
| `r_lightstyle` | `-1` | Фильтр по номеру стиля освещения | — | [Д](../src_main/engine/matsys_interface.cpp#L95) |
| `r_lockpvs` | `0` | Фиксация текущего набора потенциально видимых листьев BSP | — | [Д](../src_main/engine/mod_vis.cpp#L17) |
| `r_lod` | `-1` | Уровень детализации моделей. −1 включает автоматический выбор | — | [Д](../src_main/engine/l_studio.cpp#L97) |
| `r_lod_noupdate` | `0` | Приостановка обновления детализации рельефа | — | [Д](../src_main/engine/dispchain.cpp#L28) |
| `r_mapextents` | `16384` | Максимальный размер карты для расчёта дальней плоскости отсечения | — | [К](../src_main/cl_dll/view.cpp#L78) |
| `r_maxmodeldecal` | `50` | Предельное число декалей модели | — | [Д](../src_main/engine/l_studio.cpp#L360) |
| `r_maxnewsamples` | `6` | Максимум новых проб освещения за обновление кэша | — | [Д](../src_main/engine/lightcache.cpp#L154) |
| `r_maxsampledist` | `128` | Предельное расстояние до пробы освещения | — | [Д](../src_main/engine/lightcache.cpp#L155) |
| `r_mdl44_autoplay` | `1` | Вычисление автоматических последовательностей анимации MDL 44 | — | [Д](../src_main/engine/mdl44_check.cpp#L63) |
| `r_mdl44_eye_debug` | `0` | Журнал цели взгляда и проекции радужки MDL 44 | — | [Д](../src_main/engine/mdl44_check.cpp#L546) |
| `r_mdl44_flex_debug` | `0` | Диагностика мимики MDL 44 | — | [К](../src_main/cl_dll/c_baseflex.cpp#L15) |
| `r_mdl44_gman_preview` | `0` | Совместимость со старыми скриптами. G-Man всегда использует штатный рендер MDL 44 | ? | [К](../src_main/cl_dll/c_baseanimating.cpp#L49) |
| `r_mdl44_ground_ik` | `1` | Постановка ног NPC на поверхность через обратную кинематику MDL 44 | — | [К](../src_main/cl_dll/c_baseanimating.cpp#L59) |
| `r_mdl44_ik_recovery` | `1` | Повтор трассировки ног, если начальная точка внутри препятствия | — | [К](../src_main/cl_dll/c_baseanimating.cpp#L50) |
| `r_mdl44_ik_recovery_debug` | `0` | Журнал повторной трассировки. 2 добавляет пробы и координаты препятствий | — | [К](../src_main/cl_dll/c_baseanimating.cpp#L51) |
| `r_mdl44_lod_debug` | `""` | Фильтр по части имени модели для вывода выбранного уровня детализации | — | [Д](../src_main/engine/mdl44_check.cpp#L652) |
| `r_mdl44_modelcache` | `1` | Совместимость со старыми скриптами. Кэш моделей MDL 44 всегда активен | ? | [Д](../src_main/engine/mdl44_check.cpp#L64) |
| `r_mdl44_precache` | `1` | Совместимость со старыми скриптами. Статические модели загружаются всегда | ? | [Д](../src_main/engine/staticpropmgr.cpp#L52) |
| `r_mdl44_rigid_entities` | `1` | Совместимость со старыми скриптами. Отрисовка сущностей MDL 44 постоянно включена | ? | [К](../src_main/cl_dll/c_baseanimating.cpp#L60) |
| `r_mdl44_transition_debug` | `0` | Журнал переходов между анимациями MDL 44 | — | [К](../src_main/cl_dll/c_baseanimating.cpp#L58) |
| `r_minnewsamples` | `3` | Минимум новых проб освещения при обновлении кэша | — | [Д](../src_main/engine/lightcache.cpp#L153) |
| `r_modelwireframedecal` | `0` | Каркасное отображение декалей на моделях | — | [Д](../src_main/engine/l_studio.cpp#L361) |
| `r_newproplighting` | `0` | Альтернативный расчёт освещения объектов | — | [Д](../src_main/engine/l_studio.cpp#L2018) |
| `r_nohw` | `0` | Отключение аппаратного пути отрисовки моделей | — | [Д](../src_main/engine/l_studio.cpp#L352) |
| `r_norefresh` | `0` | Подавление обновления изображения игрового мира | — | [Д](../src_main/engine/matsys_interface.cpp#L88) |
| `r_nosw` | `0` | Отключение программного пути отрисовки моделей | — | [Д](../src_main/engine/l_studio.cpp#L353) |
| `r_novis` | `0` | Игнорирование предварительно вычисленной видимости карты | — | [Д](../src_main/engine/mod_vis.cpp#L16) |
| `r_occludeemaxarea` | `5` | Максимальная доля экрана в процентах для проверки скрытия объекта | — | [Д](../src_main/engine/OcclusionSystem.cpp#L42) |
| `r_occluderminarea` | `5` | Минимальная доля экрана в процентах для использования заслоняющей поверхности | — | [Д](../src_main/engine/OcclusionSystem.cpp#L41) |
| `r_occludermincount` | `6` | Минимум используемых заслоняющих поверхностей независимо от размера | — | [Д](../src_main/engine/OcclusionSystem.cpp#L39) |
| `r_occlusion` | `1` | Отсечение объектов, скрытых другой геометрией | — | [Д](../src_main/engine/OcclusionSystem.cpp#L38) |
| `r_occlusionspew` | `0` | Вывод статистики отсечения скрытых объектов | — | [Д](../src_main/engine/OcclusionSystem.cpp#L40) |
| `r_overlaywireframe` | `0` | Каркасное отображение накладок на поверхности | — | [Д](../src_main/engine/Overlay.cpp#L30) |
| `r_PortalTestEnts` | `0` | Отсечение сущностей по объёму видимости порталов | — | [К](../src_main/cl_dll/clientleafsystem.cpp#L28) |
| `r_radiosity` | `2` | Режим расчёта отражённого освещения | — | [Д](../src_main/engine/lightcache.cpp#L149) |
| `r_raindensity` | `0.003` | Плотность дождя | — | [К](../src_main/cl_dll/c_effects.cpp#L150) |
| `r_rainlength` | `0.075f` | Длина следа капли дождя | — | [К](../src_main/cl_dll/c_effects.cpp#L152) |
| `r_rainspeed` | `600.0f` | Скорость падения капель | — | [К](../src_main/cl_dll/c_effects.cpp#L153) |
| `r_rainwidth` | `0.35f` | Ширина следа капли | — | [К](../src_main/cl_dll/c_effects.cpp#L151) |
| `r_renderoverlayfragment` | `1` | Отрисовка отдельных фрагментов накладок | — | [Д](../src_main/engine/Overlay.cpp#L29) |
| `r_ropetranslucent` | `1` | Полупрозрачность верёвок | — | [К](../src_main/cl_dll/c_rope.cpp#L77) |
| `r_shadowids` | `0` | Показ идентификаторов теней | — | [Д](../src_main/engine/shadowmgr.cpp#L365) |
| `r_shadowlod` | `-1` | Уровень детализации моделей для теней | — | [Д](../src_main/engine/l_studio.cpp#L1706) |
| `r_shadowmaxrendered` | `32` | Максимум отрисовываемых теней | — | [К](../src_main/cl_dll/clientshadowmgr.cpp#L553) |
| `r_shadows` | `1` | Отрисовка теней | — | [К](../src_main/cl_dll/clientshadowmgr.cpp#L552), [Д](../src_main/engine/shadowmgr.cpp#L363) |
| `r_shadowwireframe` | `0` | Каркасная визуализация теней | — | [Д](../src_main/engine/shadowmgr.cpp#L364) |
| `r_showenvcubemap` | `0` | Показ кубической карты окружения | — | [Д](../src_main/engine/l_studio.cpp#L343) |
| `r_skin` | `0` | Принудительный выбор варианта текстур модели | — | [Д](../src_main/engine/l_studio.cpp#L358) |
| `r_skybox` | `1` | Отрисовка неба | — | [К](../src_main/cl_dll/view_scene.cpp#L70) |
| `r_snapportal` | `-1` | Однократная визуализация объёма видимости указанной области портала | — | [Д](../src_main/engine/r_areaportal.cpp#L293) |
| `r_speeds` | `0` | Статистика производительности рендера | — | [К](../src_main/cl_dll/c_rope.cpp#L75), [Д](../src_main/engine/matsys_interface.cpp#L89) |
| `r_Speeds_Background_Alpha` | `200` | Непрозрачность фона статистики r_speeds | — | [Д](../src_main/engine/displaystats.cpp#L44) |
| `r_Speeds_Background_Pad` | `5` | Отступ от текста статистики r_speeds | — | [Д](../src_main/engine/displaystats.cpp#L43) |
| `r_speedsquiet` | `0` | Сокращение вывода статистики рендера | A | [Д](../src_main/engine/matsys_interface.cpp#L90) |
| `r_spewleaf` | `0` | Вывод сведений о текущем листе BSP | Лок. | [Д](../src_main/engine/gl_rsurf.cpp#L2175) |
| `r_staticlighting` | `1` | Статическое освещение моделей | — | [Д](../src_main/engine/l_studio.cpp#L344) |
| `r_teeth` | `1` | Отрисовка зубов персонажей | — | [Д](../src_main/engine/l_studio.cpp#L354) |
| `r_traceglow` | `0` | Проверка видимости светящихся объектов трассировкой | — | [К](../src_main/cl_dll/c_sprite.cpp#L19) |
| `r_TransitionSensitivity` | `6` | Чувствительность смены детализации. Меньшие значения делают переходы заметнее | — | [К](../src_main/cl_dll/view_scene.cpp#L92) |
| `r_useambientcube` | `1` | Фоновое освещение моделей по шести направлениям | — | [Д](../src_main/engine/l_studio.cpp#L359) |
| `r_vehicleBrakeRate` | `1.5` | Коэффициент торможения транспорта | C | [С](../src_main/dlls/fourwheelvehiclephysics.cpp#L29) |
| `r_vehicleDrawDebug` | `0` | Отладочная визуализация транспорта | C | [С](../src_main/dlls/fourwheelvehiclephysics.cpp#L28) |
| `r_VehicleViewClamp` | `1` | Ограничение углов камеры в транспорте | C | [К](../src_main/cl_dll/c_prop_vehicle.cpp#L38) |
| `r_VehicleViewDampen` | `1` | Сглаживание колебаний камеры в транспорте | C | [К](../src_main/cl_dll/c_prop_vehicle.cpp#L39) |
| `r_viewcubemap` | `0` | Просмотр кубической карты в кадре | ? | [К](../src_main/cl_dll/view.cpp#L74) |
| `r_viewcubemapsize` | `96` | Размер окна просмотра кубической карты | A ? | [К](../src_main/cl_dll/view.cpp#L75) |
| `r_visocclusion` | `0` | Каркасная визуализация отсечения скрытых объектов | — | [Д](../src_main/engine/OcclusionSystem.cpp#L37) |
| `r_vk_experimental` | `0` | Экспериментальное освещение, тени и подводные эффекты Vulkan | — | [Д](../src_main/engine/gl_rlight.cpp#L71) |
| `r_vk_shadow_quality` | `2` | Динамические тени Vulkan. 0 отключает, 1 даёт резкие края, 2 включает фильтрацию | — | [Д](../src_main/engine/gl_rlight.cpp#L72) |
| `r_vk_shadow_radius` | `2.5` | Радиус фильтра теней Vulkan в текселях | — | [Д](../src_main/engine/gl_rlight.cpp#L73) |
| `r_watercullenable` | `0` | Отсечение геометрии при отрисовке воды | — | [К](../src_main/cl_dll/view_scene.cpp#L60) |
| `r_watercullheight` | `25` | Высотный порог отсечения для воды | — | [К](../src_main/cl_dll/view_scene.cpp#L59) |
| `r_WaterDrawReflection` | `1` | Отражения в воде | — | [К](../src_main/cl_dll/view_scene.cpp#L51) |
| `r_WaterDrawRefraction` | `1` | Преломление света в воде | — | [К](../src_main/cl_dll/view_scene.cpp#L50) |
| `r_worldlightmin` | `0.005` | Порог влияния источника света мира | — | [Д](../src_main/engine/lightcache.cpp#L150) |
| `r_worldlights` | `2` | Число источников света мира, учитываемых для вершины | — | [Д](../src_main/engine/lightcache.cpp#L148) |
| `rate` | `10000` | Максимальный объём данных от сервера в байтах в секунду | A U | [Д](../src_main/engine/cl_main.cpp#L119) |
| `rcon_address` | `""` | Адрес сервера для удалённого администрирования вне игровой сессии | — | [Д](../src_main/engine/cl_main.cpp#L109) |
| `rcon_password` | `""` | Пароль удалённого администрирования | — | [Д](../src_main/engine/host_cmd.cpp#L66) |
| `rcon_port` | `0` | Порт удалённого администрирования вне игровой сессии | — | [Д](../src_main/engine/cl_main.cpp#L110) |
| `room_delay` | `0` | Задержка отражённого звука в секундах | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6491) |
| `room_dlylp` | `1` | Фильтр низких частот для задержанного звука | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6493) |
| `room_feedback` | `0.2` | Коэффициент обратной связи эха | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6492) |
| `room_left` | `0` | Задержка левого канала | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6507) |
| `room_lp` | `0` | Фильтр низких частот для акустики помещения | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6512) |
| `room_mod` | `0` | Модуляция звука помещения | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6513) |
| `room_off_l` | `0` | Отключение старых акустических эффектов комнаты | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6521) |
| `room_refl` | `0.7` | Длительность затухания реверберации | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6500) |
| `room_rvblp` | `1` | Фильтр низких частот для реверберации | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6501) |
| `room_size` | `0` | Акустический размер помещения. 0 отключает эффект | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6499) |
| `room_type` | `0` | Профиль акустики помещения | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L5286) |
| `room_type_l` | `0` | Номер старого профиля акустики для совместимости | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6517) |
| `rope_collide` | `1` | Столкновения верёвок с геометрией мира | — | [К](../src_main/cl_dll/c_rope.cpp#L63) |
| `rope_drawlines` | `0` | Отладочный вывод верёвок линиями | — | [К](../src_main/cl_dll/c_rope.cpp#L61) |
| `rope_shake` | `0` | Раскачивание верёвок | — | [К](../src_main/cl_dll/c_rope.cpp#L60) |
| `rope_smooth` | `1` | Сглаживание краёв верёвок | — | [К](../src_main/cl_dll/c_rope.cpp#L65) |
| `rope_smooth_enlarge` | `1.4` | Расширение изображения верёвки для сглаживания | — | [К](../src_main/cl_dll/c_rope.cpp#L66) |
| `rope_smooth_maxalpha` | `0.5` | Верхняя граница непрозрачности при сглаживании | — | [К](../src_main/cl_dll/c_rope.cpp#L72) |
| `rope_smooth_maxalphawidth` | `1.75` | Ширина верёвки на экране для максимальной непрозрачности | — | [К](../src_main/cl_dll/c_rope.cpp#L71) |
| `rope_smooth_minalpha` | `0.2` | Нижняя граница непрозрачности при сглаживании | — | [К](../src_main/cl_dll/c_rope.cpp#L69) |
| `rope_smooth_minwidth` | `0.3` | Минимальная ширина сглаженной верёвки на экране | — | [К](../src_main/cl_dll/c_rope.cpp#L68) |
| `rope_subdiv` | `2` (0…8) | Число дополнительных делений сегмента верёвки | — | [К](../src_main/cl_dll/c_rope.cpp#L62) |
| `rope_wind_dist` | `1000` | Дальность расчёта слабых порывов ветра для верёвок | — | [К](../src_main/cl_dll/c_rope.cpp#L79) |

[К указателю](#указатель)

## Переменные S до sk

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `save_history_count` | `1` (0…99) | Число предыдущих быстрых и автоматических сохранений в истории | — | [Д](../src_main/engine/host_saverestore.cpp#L56) |
| `scene_allowoverrides` | `1` | Разрешение индивидуальных выражений лица модели в сценах | — | [С](../src_main/dlls/baseflex.cpp#L39) |
| `scene_print` | `0` | Журнал времени и событий сцен | — | [С](../src_main/dlls/sceneentity.cpp#L43) |
| `scr_centertime` | `2` | Длительность показа текста в центре экрана | — | [К](../src_main/cl_dll/vgui_centerstringpanel.cpp#L30) |
| `scr_connectmsg` | `0` | Основная строка сообщения о подключении | — | [Д](../src_main/engine/gl_screen.cpp#L28) |
| `scr_connectmsg1` | `0` | Первая дополнительная строка при подключении | — | [Д](../src_main/engine/gl_screen.cpp#L29) |
| `scr_connectmsg2` | `0` | Вторая дополнительная строка при подключении | — | [Д](../src_main/engine/gl_screen.cpp#L30) |
| `scr_downloading` | `-1` | Состояние индикатора загрузки файлов | — | [Д](../src_main/engine/gl_screen.cpp#L31) |
| `scr_printspeed` | `8` | Скорость появления символов центральной надписи | ? | [К](../src_main/cl_dll/vgui_centerstringpanel.cpp#L29) |
| `sensitivity` | `3` (0.1…100) | Чувствительность мыши | A | [К](../src_main/cl_dll/in_mouse.cpp#L42) |
| `servercfgfile` | `server.cfg` | Конфигурационный файл выделенного сервера | — | [С](../src_main/dlls/game.cpp#L22) |
| `showhitlocation` | `0` | Визуализация точек попадания при стрельбе NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L96) |
| `showparticlecounts` | `0` | Число отрисованных частиц за кадр | ? | [К](../src_main/cl_dll/cdll_client_int.cpp#L132) |
| `showsniperdist` | `0` | Вывод дистанции для снайпера | — | [С](../src_main/dlls/hl2_dll/proto_sniper.cpp#L41) |
| `showsniperlines` | `0` | Визуализация линий прицеливания снайпера | — | [С](../src_main/dlls/hl2_dll/proto_sniper.cpp#L39) |
| `showtriggers` | `0` | Отображение триггеров уровня | — | [С](../src_main/dlls/triggers.cpp#L51) |
| `singlestep` | `0` | Покадровый режим. Для одного шага задайте next 1 | — | [Д](../src_main/engine/host.cpp#L180) |

[К указателю](#указатель)

## Переменные sk

Параметры сложности, урона и снаряжения. Значения из конфигураций могут отличаться от исходных, особенно у переменных с нулевым начальным значением.

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `sk_ally_regen_time` | `0.3003` | Секунды на восстановление единицы здоровья важного союзника на обычной сложности | — | [С](../src_main/dlls/npc_talker.cpp#L31) |
| `sk_ammo_qty_scale1` | `1.20` | Множитель количества патронов на лёгкой сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L45) |
| `sk_ammo_qty_scale2` | `1.00` | Множитель количества патронов на обычной сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L46) |
| `sk_ammo_qty_scale3` | `0.60` | Множитель количества патронов на высокой сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L47) |
| `sk_antlion_health` | `0` | Начальное здоровье муравьиного льва | — | [С](../src_main/dlls/hl2_dll/npc_antlion.cpp#L55) |
| `sk_antlion_jump_damage` | `0` | Урон муравьиного льва при атаке в прыжке | ? | [С](../src_main/dlls/hl2_dll/npc_antlion.cpp#L57) |
| `sk_antlion_swipe_damage` | `0` | Урон взмахом лапы муравьиного льва | — | [С](../src_main/dlls/hl2_dll/npc_antlion.cpp#L56) |
| `sk_antliongrub_health` | `0` | Начальное здоровье личинки муравьиного льва | — | [С](../src_main/dlls/hl2_dll/npc_antliongrub.cpp#L29) |
| `sk_antlionguard_dmg_charge` | `0` | Урон от тарана стража муравьиных львов | — | [С](../src_main/dlls/hl2_dll/npc_antlionguard.cpp#L42) |
| `sk_antlionguard_dmg_shove` | `0` | Урон от толчка стража муравьиных львов | — | [С](../src_main/dlls/hl2_dll/npc_antlionguard.cpp#L43) |
| `sk_antlionguard_health` | `0` | Начальное здоровье стража муравьиных львов | — | [С](../src_main/dlls/hl2_dll/npc_antlionguard.cpp#L331) |
| `sk_ar2_grenade_radius` | `0` | Радиус взрыва гранаты AR2 | — | [С](../src_main/dlls/hl2_dll/grenade_ar2.cpp#L27) |
| `sk_assassin_health` | `150` | Начальное здоровье ассасина | — | [С](../src_main/dlls/hl2_dll/npc_assassin.cpp#L19) |
| `sk_barnacle_health` | `0` | Начальное здоровье барнакла | — | [С](../src_main/dlls/hl2_dll/npc_barnacle.cpp#L30) |
| `sk_barney_health` | `0` | Начальное здоровье Барни | ? | [С](../src_main/dlls/hl2_dll/npc_barney.cpp#L34) |
| `sk_battery` | `0` | Заряд брони от одной батареи | — | [С](../src_main/dlls/hl2_dll/item_battery.cpp#L15) |
| `sk_bullseye_health` | `0` | Начальное здоровье мишени npc_bullseye | — | [С](../src_main/dlls/hl2_dll/npc_bullseye.cpp#L77) |
| `sk_bullsquid_dmg_bite` | `0` | Урон укуса буллсквида | — | [С](../src_main/dlls/hl2_dll/npc_bullsquid.cpp#L40) |
| `sk_bullsquid_dmg_whip` | `0` | Урон удара хвостом буллсквида | — | [С](../src_main/dlls/hl2_dll/npc_bullsquid.cpp#L41) |
| `sk_bullsquid_health` | `0` | Начальное здоровье буллсквида | — | [С](../src_main/dlls/hl2_dll/npc_bullsquid.cpp#L39) |
| `sk_citizen_giveammo_player_delay` | `10` | Интервал выдачи боеприпасов игроку гражданином | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L41) |
| `sk_citizen_heal_ally` | `30` | Количество здоровья, которое медик восстанавливает союзнику | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L55) |
| `sk_citizen_heal_ally_delay` | `20` | Интервал лечения союзника медиком | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L56) |
| `sk_citizen_heal_ally_min_pct` | `0.90` | Порог доли здоровья союзника для начала лечения | ? | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L57) |
| `sk_citizen_heal_any_delay` | `8` | Минимальная пауза между действиями медика по лечению | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L51) |
| `sk_citizen_heal_player` | `25` | Количество здоровья, которое медик восстанавливает игроку | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L52) |
| `sk_citizen_heal_player_delay` | `25` | Интервал лечения игрока медиком | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L53) |
| `sk_citizen_heal_player_min_forced` | `10` | Минимальный объём лечения по запросу игрока | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L58) |
| `sk_citizen_heal_player_min_pct` | `0.60` | Порог доли здоровья игрока, при котором медик предлагает помощь | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L54) |
| `sk_citizen_health` | `0` | Начальное здоровье гражданина | — | [С](../src_main/dlls/hl2_dll/npc_citizen17.cpp#L84) |
| `sk_combine_ball_search_radius` | `512` | Радиус поиска целей энергетическим шаром | — | [С](../src_main/dlls/hl2_dll/prop_combine_ball.cpp#L16) |
| `sk_combine_elite_health` | `0` | Начальное здоровье элитного солдата Альянса | — | [С](../src_main/dlls/hl2_dll/npc_combinee.cpp#L25) |
| `sk_combine_elite_kick` | `0` | Урон удара ногой элитного солдата Альянса | — | [С](../src_main/dlls/hl2_dll/npc_combinee.cpp#L26) |
| `sk_combine_guard_health` | `70` | Начальное здоровье гвардейца Альянса (combine_guard) | — | [С](../src_main/dlls/hl2_dll/npc_combines.cpp#L27) |
| `sk_combine_s_health` | `0` | Начальное здоровье солдата Альянса | — | [С](../src_main/dlls/hl2_dll/npc_combines.cpp#L26) |
| `sk_combine_s_kick` | `0` | Урон удара ногой обычного солдата Альянса | — | [С](../src_main/dlls/hl2_dll/npc_combines.cpp#L28) |
| `sk_combineball_seek_angle` | `15` | Угол поиска цели энергетическим шаром в градусах | — | [С](../src_main/dlls/hl2_dll/prop_combine_ball.cpp#L15) |
| `sk_combineguard_health` | `0` | Начальное здоровье гвардейца Альянса (combineguard) | ? | [С](../src_main/dlls/hl2_dll/npc_combineguard.cpp#L176) |
| `sk_crow_health` | `5` | Начальное здоровье вороны | — | [С](../src_main/dlls/hl2_dll/npc_crow.cpp#L112) |
| `sk_crow_melee_dmg` | `0` | Урон вороны в ближнем бою | ? | [С](../src_main/dlls/hl2_dll/npc_crow.cpp#L113) |
| `sk_dmg_energy_grenade` | `0` | Урон энергетической гранаты | — | [С](../src_main/dlls/hl2_dll/grenade_energy.cpp#L16) |
| `sk_dmg_homer_grenade` | `0` | Урон самонаводящейся гранаты | — | [С](../src_main/dlls/hl2_dll/grenade_homer.cpp#L30) |
| `sk_dmg_inflict_scale1` | `1.50` | Множитель урона, наносимого игроком на лёгкой сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L39) |
| `sk_dmg_inflict_scale2` | `1.00` | Множитель урона, наносимого игроком на обычной сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L40) |
| `sk_dmg_inflict_scale3` | `0.75` | Множитель урона, наносимого игроком на высокой сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L41) |
| `sk_dmg_pathfollower_grenade` | `0` | Урон гранаты, летящей по заданному пути | — | [С](../src_main/dlls/hl2_dll/grenade_pathfollower.cpp#L24) |
| `sk_dmg_sniper_penetrate_npc` | `0` | Урон от снайперского выстрела NPC после пробития препятствия | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L156) |
| `sk_dmg_sniper_penetrate_plr` | `0` | Урон от снайперского выстрела игрока после пробития препятствия | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L155) |
| `sk_dmg_spit_grenade` | `0` | Урон кислотного плевка | — | [С](../src_main/dlls/hl2_dll/grenade_spit.cpp#L24) |
| `sk_dmg_take_scale1` | `0.50` | Множитель урона, получаемого игроком на лёгкой сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L42) |
| `sk_dmg_take_scale2` | `1.00` | Множитель урона, получаемого игроком на обычной сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L43) |
| `sk_dmg_take_scale3` | `1.50` | Множитель урона, получаемого игроком на высокой сложности | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L44) |
| `sk_dmg_tripwire` | `0` | Урон от растяжки | — | [С](../src_main/dlls/hl2_dll/grenade_tripwire.cpp#L17) |
| `sk_dmg_wscanner_grenade` | `0` | Урон гранаты сканера WScanner | — | [С](../src_main/dlls/hl2_dll/grenade_scanner.cpp#L22) |
| `sk_dynamic_resupply_modifier` | `1.0` | Множитель целевого запаса здоровья и боеприпасов при динамической выдаче | — | [С](../src_main/dlls/hl2_dll/item_dynamic_resupply.cpp#L16) |
| `sk_energy_grenade_radius` | `0` | Радиус взрыва энергетической гранаты | — | [С](../src_main/dlls/hl2_dll/grenade_energy.cpp#L17) |
| `sk_env_headcrabcanister_shake_amplitude` | `50` | Сила тряски при падении капсулы с хедкрабами | — | [С](../src_main/dlls/env_headcrabcanister.cpp#L31) |
| `sk_env_headcrabcanister_shake_radius` | `1024` | Радиус тряски от капсулы с хедкрабами | — | [С](../src_main/dlls/env_headcrabcanister.cpp#L32) |
| `sk_env_headcrabcanister_shake_radius_vehicle` | `2500` | Радиус тряски от капсулы для игрока в транспорте | — | [С](../src_main/dlls/env_headcrabcanister.cpp#L33) |
| `sk_fraggrenade_radius` | `0` | Радиус взрыва осколочной гранаты | — | [С](../src_main/dlls/hl2_dll/grenade_frag.cpp#L14) |
| `sk_gunship_burst_dist` | `1048` | Длина зоны обстрела штурмовиком | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L63) |
| `sk_gunship_burst_min` | `800` | Порог расстояния для начала очереди штурмовика | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L62) |
| `sk_gunship_burst_miss` | `15` | Число намеренных промахов в очереди штурмовика | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L61) |
| `sk_gunship_burst_size` | `15` | Размер очереди пушки штурмовика | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L60) |
| `sk_gunship_health_increments` | `5` | Число этапов потери здоровья штурмовика при попаданиях | — | [С](../src_main/dlls/hl2_dll/npc_combinegunship.cpp#L59) |
| `sk_headcrab_fast_health` | `0` | Начальное здоровье быстрого хедкраба | ? | [С](../src_main/dlls/hl2_dll/npc_headcrab.cpp#L125) |
| `sk_headcrab_health` | `0` | Начальное здоровье обычного хедкраба | — | [С](../src_main/dlls/hl2_dll/npc_headcrab.cpp#L124) |
| `sk_headcrab_melee_dmg` | `0` | Урон хедкраба в ближнем бою | — | [С](../src_main/dlls/hl2_dll/npc_headcrab.cpp#L127) |
| `sk_headcrab_poison_health` | `0` | Начальное здоровье ядовитого хедкраба | — | [С](../src_main/dlls/hl2_dll/npc_headcrab.cpp#L126) |
| `sk_healthcharger` | `0` | Запас здоровья настенной медицинской станции | — | [С](../src_main/dlls/hl2_dll/item_healthkit.cpp#L17) |
| `sk_healthkit` | `0` | Количество здоровья от аптечки | — | [С](../src_main/dlls/hl2_dll/item_healthkit.cpp#L15) |
| `sk_healthvial` | `0` | Количество здоровья от ампулы | — | [С](../src_main/dlls/hl2_dll/item_healthkit.cpp#L16) |
| `sk_helicopter_health` | `100` | Начальное здоровье вертолёта | — | [С](../src_main/dlls/hl2_dll/npc_attackchopper.cpp#L58) |
| `sk_homer_grenade_radius` | `0` | Радиус взрыва самонаводящейся гранаты | — | [С](../src_main/dlls/hl2_dll/grenade_homer.cpp#L31) |
| `sk_Houndeye_dmg_blast` | `0` | Урон звуковой волной хаундая | — | [С](../src_main/dlls/hl2_dll/npc_houndeye.cpp#L38) |
| `sk_Houndeye_health` | `0` | Начальное здоровье хаундая | — | [С](../src_main/dlls/hl2_dll/npc_houndeye.cpp#L37) |
| `sk_ichthyosaur_health` | `0` | Начальное здоровье ихтиозавра | — | [С](../src_main/dlls/hl2_dll/npc_ichthyosaur.cpp#L30) |
| `sk_ichthyosaur_melee_dmg` | `0` | Урон ихтиозавра в ближнем бою | — | [С](../src_main/dlls/hl2_dll/npc_ichthyosaur.cpp#L31) |
| `sk_manhack_health` | `0` | Начальное здоровье мэнхэка | — | [С](../src_main/dlls/hl2_dll/npc_manhack.cpp#L70) |
| `sk_manhack_melee_dmg` | `0` | Урон лезвий мэнхэка | — | [С](../src_main/dlls/hl2_dll/npc_manhack.cpp#L71) |
| `sk_max_357` | `12` | Максимальный боезапас — револьвер .357 | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L110) |
| `sk_max_ar2_altfire` | `3` | Максимальный боезапас — дополнительный заряд AR2 | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L114) |
| `sk_max_ar2_grenade` | `0` | Максимальный боезапас — граната AR2 | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L153) |
| `sk_max_brickbat` | `0` | Максимальный боезапас — брошенный предмет Brickbat | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L149) |
| `sk_max_buckshot` | `0` | Максимальный боезапас — дробь | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L126) |
| `sk_max_crossbow` | `10` | Максимальный боезапас — арбалет | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L113) |
| `sk_max_flare_round` | `0` | Максимальный боезапас — сигнальный заряд | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L122) |
| `sk_max_grenade` | `0` | Максимальный боезапас — граната | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L145) |
| `sk_max_large_round` | `0` | Максимальный боезапас — крупнокалиберный патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L118) |
| `sk_max_medium_round` | `0` | Максимальный боезапас — патрон среднего калибра | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L106) |
| `sk_max_ml_grenade` | `0` | Максимальный боезапас — граната ML | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L130) |
| `sk_max_molotov` | `0` | Максимальный боезапас — коктейль Молотова | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L141) |
| `sk_max_slam` | `0` | Максимальный боезапас — заряд SLAM | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L136) |
| `sk_max_small_round` | `0` | Максимальный боезапас — малокалиберный патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L102) |
| `sk_max_sniper_round` | `0` | Максимальный боезапас — снайперский патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L134) |
| `sk_max_tripwire` | `0` | Максимальный боезапас — растяжка | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L137) |
| `sk_metropolice_health` | `0` | Начальное здоровье сотрудника метрополиции | — | [С](../src_main/dlls/hl2_dll/npc_metropolice.cpp#L33) |
| `sk_metropolice_simple_health` | `26` | Начальное здоровье упрощённого варианта метрополицейского | — | [С](../src_main/dlls/hl2_dll/npc_metropolice.cpp#L35) |
| `sk_molotov_radius` | `0` | Радиус действия коктейля Молотова | — | [С](../src_main/dlls/hl2_dll/grenade_molotov.cpp#L33) |
| `sk_mortarsynth_health` | `0` | Начальное здоровье синтета-миномётчика | — | [С](../src_main/dlls/hl2_dll/npc_mortarsynth.cpp#L45) |
| `sk_npc_arm` | `1` | Множитель урона при попадании в руку NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L94) |
| `sk_npc_chest` | `1` | Множитель урона при попадании в грудь NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L92) |
| `sk_npc_dmg_357` | `40` | Урон от NPC — револьвер .357 | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L109) |
| `sk_npc_dmg_alyxgun` | `3` | Урон от NPC — пистолет Аликс | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L34) |
| `sk_npc_dmg_ar2` | `3` | Урон от NPC — импульсная винтовка AR2 | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L38) |
| `sk_npc_dmg_ar2_grenade` | `0` | Урон от NPC — граната AR2 | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L152) |
| `sk_npc_dmg_brickbat` | `0` | Урон от NPC — брошенный предмет Brickbat | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L148) |
| `sk_npc_dmg_buckshot` | `0` | Урон от NPC — дробь | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L125) |
| `sk_npc_dmg_combineball` | `15` | Урон от NPC — энергетический шар | — | [С](../src_main/dlls/hl2_dll/prop_combine_ball.cpp#L17) |
| `sk_npc_dmg_crossbow` | `10` | Урон от NPC — арбалет | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L112) |
| `sk_npc_dmg_crowbar` | `0` | Урон от NPC — монтировка | — | [С](../src_main/dlls/hl2_dll/weapon_crowbar.cpp#L20) |
| `sk_npc_dmg_dropship` | `5` | Урон от NPC — пушка контейнера транспортника | — | [С](../src_main/dlls/hl2_dll/npc_combinedropship.cpp#L53) |
| `sk_npc_dmg_flare_round` | `0` | Урон от NPC — сигнальный заряд | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L121) |
| `sk_npc_dmg_fraggrenade` | `0` | Урон от NPC — осколочная граната | — | [С](../src_main/dlls/hl2_dll/grenade_frag.cpp#L13) |
| `sk_npc_dmg_grenade` | `0` | Урон от NPC — граната | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L144) |
| `sk_npc_dmg_iceaxe` | `0` | Урон от NPC — ледоруб | — | [С](../src_main/dlls/hl2_dll/weapon_iceaxe.cpp#L23) |
| `sk_npc_dmg_large_round` | `0` | Урон от NPC — крупнокалиберный патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L117) |
| `sk_npc_dmg_medium_round` | `0` | Урон от NPC — патрон среднего калибра | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L105) |
| `sk_npc_dmg_ml_grenade` | `0` | Урон от NPC — граната ML | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L129) |
| `sk_npc_dmg_molotov` | `0` | Урон от NPC — коктейль Молотова | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L140) |
| `sk_npc_dmg_pistol` | `3` | Урон от NPC — пистолет | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L32) |
| `sk_npc_dmg_satchel` | `0` | Урон от NPC — подрывной заряд | ? | [С](../src_main/dlls/hl2_dll/grenade_satchel.cpp#L23) |
| `sk_npc_dmg_small_round` | `0` | Урон от NPC — малокалиберный патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L101) |
| `sk_npc_dmg_smg1` | `3` | Урон от NPC — пистолет-пулемёт SMG1 | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L36) |
| `sk_npc_dmg_sniper_round` | `0` | Урон от NPC — снайперский патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L133) |
| `sk_npc_dmg_stunstick` | `0` | Урон от NPC — электродубинка | — | [С](../src_main/dlls/hl2_dll/weapon_stunstick.cpp#L26) |
| `sk_npc_dmg_tripmine` | `0` | Урон от NPC — лазерная мина | ? | [С](../src_main/dlls/hl2_dll/grenade_tripmine.cpp#L18) |
| `sk_npc_head` | `2` | Множитель урона при попадании в голову NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L91) |
| `sk_npc_leg` | `1` | Множитель урона при попадании в ногу NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L95) |
| `sk_npc_stomach` | `1` | Множитель урона при попадании в живот NPC | — | [С](../src_main/dlls/ai_basenpc.cpp#L93) |
| `sk_pathfollower_grenade_radius` | `0` | Радиус взрыва гранаты, следующей по заданному пути | — | [С](../src_main/dlls/hl2_dll/grenade_pathfollower.cpp#L25) |
| `sk_player_arm` | `1` | Множитель урона при попадании в руку игрока | — | [С](../src_main/dlls/player.cpp#L110) |
| `sk_player_chest` | `1` | Множитель урона при попадании в грудь игрока | — | [С](../src_main/dlls/player.cpp#L108) |
| `sk_player_head` | `2` | Множитель урона при попадании в голову игрока | — | [С](../src_main/dlls/player.cpp#L107) |
| `sk_player_leg` | `1` | Множитель урона при попадании в ногу игрока | — | [С](../src_main/dlls/player.cpp#L111) |
| `sk_player_stomach` | `1` | Множитель урона при попадании в живот игрока | — | [С](../src_main/dlls/player.cpp#L109) |
| `sk_plr_dmg_357` | `40` | Урон от игрока — револьвер .357 | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L108) |
| `sk_plr_dmg_alyxgun` | `5` | Урон от игрока — пистолет Аликс | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L33) |
| `sk_plr_dmg_ar2` | `8` | Урон от игрока — импульсная винтовка AR2 | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L37) |
| `sk_plr_dmg_ar2_grenade` | `0` | Урон от игрока — граната AR2 | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L151) |
| `sk_plr_dmg_brickbat` | `0` | Урон от игрока — брошенный предмет Brickbat | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L147) |
| `sk_plr_dmg_buckshot` | `0` | Урон от игрока — дробь | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L124) |
| `sk_plr_dmg_crossbow` | `100` | Урон от игрока — арбалет | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L111) |
| `sk_plr_dmg_crowbar` | `0` | Урон от игрока — монтировка | — | [С](../src_main/dlls/hl2_dll/weapon_crowbar.cpp#L19) |
| `sk_plr_dmg_flare_round` | `0` | Урон от игрока — сигнальный заряд | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L120) |
| `sk_plr_dmg_fraggrenade` | `0` | Урон от игрока — осколочная граната | — | [С](../src_main/dlls/hl2_dll/grenade_frag.cpp#L12) |
| `sk_plr_dmg_gauss` | `0` | Урон от игрока — пушка Гаусса | — | [С](../src_main/dlls/hl2_dll/weapon_gauss.cpp#L104) |
| `sk_plr_dmg_grenade` | `0` | Урон от игрока — граната | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L143) |
| `sk_plr_dmg_iceaxe` | `0` | Урон от игрока — ледоруб | — | [С](../src_main/dlls/hl2_dll/weapon_iceaxe.cpp#L22) |
| `sk_plr_dmg_large_round` | `0` | Урон от игрока — крупнокалиберный патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L116) |
| `sk_plr_dmg_medium_round` | `0` | Урон от игрока — патрон среднего калибра | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L104) |
| `sk_plr_dmg_ml_grenade` | `0` | Урон от игрока — граната ML | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L128) |
| `sk_plr_dmg_molotov` | `0` | Урон от игрока — коктейль Молотова | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L139) |
| `sk_plr_dmg_pistol` | `5` | Урон от игрока — пистолет | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L31) |
| `sk_plr_dmg_satchel` | `0` | Урон от игрока — подрывной заряд | — | [С](../src_main/dlls/hl2_dll/grenade_satchel.cpp#L22) |
| `sk_plr_dmg_small_round` | `0` | Урон от игрока — малокалиберный патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L100) |
| `sk_plr_dmg_smg1` | `4` | Урон от игрока — пистолет-пулемёт SMG1 | R | [С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L35) |
| `sk_plr_dmg_sniper_round` | `0` | Урон от игрока — снайперский патрон | R | [К+С](../src_main/game_shared/hl2/hl2_gamerules.cpp#L132) |
| `sk_plr_dmg_stunstick` | `0` | Урон от игрока — электродубинка | — | [С](../src_main/dlls/hl2_dll/weapon_stunstick.cpp#L25) |
| `sk_plr_dmg_tripmine` | `0` | Урон от игрока — лазерная мина | — | [С](../src_main/dlls/hl2_dll/grenade_tripmine.cpp#L17) |
| `sk_plr_max_dmg_gauss` | `0` | Максимальный урон пушки Гаусса игрока | — | [С](../src_main/dlls/hl2_dll/weapon_gauss.cpp#L105) |
| `sk_rollermine_shock` | `0` | Электрический удар шаровой мины | — | [С](../src_main/dlls/hl2_dll/npc_rollermine.cpp#L39) |
| `sk_rollermine_vehicle_intercept` | `1` | Разрешение шаровой мине перехватывать транспорт | — | [С](../src_main/dlls/hl2_dll/npc_rollermine.cpp#L41) |
| `sk_satchel_radius` | `0` | Радиус взрыва подрывного заряда | — | [С](../src_main/dlls/hl2_dll/grenade_satchel.cpp#L24) |
| `sk_scanner_dmg_dive` | `0` | Урон сканера при атаке в пикировании | — | [С](../src_main/dlls/hl2_dll/npc_scanner.cpp#L85) |
| `sk_scanner_dmg_gas` | `0` | Урон газа сканера | ? | [С](../src_main/dlls/hl2_dll/npc_scanner.cpp#L84) |
| `sk_scanner_health` | `0` | Начальное здоровье сканера | — | [С](../src_main/dlls/hl2_dll/npc_scanner.cpp#L83) |
| `sk_spit_grenade_radius` | `0` | Радиус действия кислотного плевка | — | [С](../src_main/dlls/hl2_dll/grenade_spit.cpp#L25) |
| `sk_sscanner_health` | `0` | Начальное здоровье сканера SScanner | — | [С](../src_main/dlls/hl2_dll/npc_sscanner.cpp#L51) |
| `sk_stalker_health` | `0` | Начальное здоровье сталкера | — | [С](../src_main/dlls/hl2_dll/npc_stalker.cpp#L58) |
| `sk_stalker_melee_dmg` | `0` | Урон сталкера в ближнем бою | — | [С](../src_main/dlls/hl2_dll/npc_stalker.cpp#L59) |
| `sk_strider_health` | `0` | Начальное здоровье страйдера | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L48) |
| `sk_strider_num_missiles1` | `5` | Число попаданий ракет для уничтожения страйдера на лёгкой сложности | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L49) |
| `sk_strider_num_missiles2` | `7` | Число попаданий ракет для уничтожения страйдера на обычной сложности | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L50) |
| `sk_strider_num_missiles3` | `7` | Число попаданий ракет для уничтожения страйдера на высокой сложности | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L51) |
| `sk_suitcharger` | `0` | Запас энергии обычной станции зарядки костюма | — | [С](../src_main/dlls/hl2_dll/func_recharge.cpp#L28) |
| `sk_suitcharger_citadel` | `0` | Запас энергии зарядной станции Цитадели | — | [С](../src_main/dlls/hl2_dll/item_suitcharger.cpp#L9) |
| `sk_suitcharger_citadel_maxarmor` | `0` | Предел брони при зарядке в Цитадели | — | [С](../src_main/dlls/hl2_dll/item_suitcharger.cpp#L10) |
| `sk_tripmine_radius` | `0` | Радиус взрыва лазерной мины | — | [С](../src_main/dlls/hl2_dll/grenade_tripmine.cpp#L19) |
| `sk_tripwire_radius` | `0` | Радиус действия растяжки | — | [С](../src_main/dlls/hl2_dll/grenade_tripwire.cpp#L18) |
| `sk_vortigaunt_armor_charge` | `30` | Целевое значение брони при зарядке вортигонтом | — | [С](../src_main/dlls/hl2_dll/npc_vortigaunt.cpp#L62) |
| `sk_vortigaunt_armor_charge_per_token` | `5` | Количество брони за одну порцию энергии вортигонта | — | [С](../src_main/dlls/hl2_dll/npc_vortigaunt.cpp#L63) |
| `sk_vortigaunt_dmg_claw` | `0` | Урон когтями вортигонта | — | [С](../src_main/dlls/hl2_dll/npc_vortigaunt.cpp#L66) |
| `sk_vortigaunt_dmg_rake` | `0` | Урон размашистым ударом вортигонта | ? | [С](../src_main/dlls/hl2_dll/npc_vortigaunt.cpp#L67) |
| `sk_vortigaunt_dmg_zap` | `0` | Урон электрическим разрядом вортигонта | — | [С](../src_main/dlls/hl2_dll/npc_vortigaunt.cpp#L68) |
| `sk_vortigaunt_health` | `0` | Начальное здоровье вортигонта | — | [С](../src_main/dlls/hl2_dll/npc_vortigaunt.cpp#L65) |
| `sk_weapon_ar2_alt_fire_duration` | `2` | Время существования энергетического шара AR2 | — | [С](../src_main/dlls/hl2_dll/weapon_ar2.cpp#L25) |
| `sk_weapon_ar2_alt_fire_mass` | `150` | Физическая масса энергетического шара AR2 | — | [С](../src_main/dlls/hl2_dll/weapon_ar2.cpp#L26) |
| `sk_weapon_ar2_alt_fire_radius` | `10` | Радиус энергетического шара AR2 | — | [С](../src_main/dlls/hl2_dll/weapon_ar2.cpp#L24) |
| `sk_wscanner_grenade_radius` | `0` | Радиус взрыва гранаты WScanner | — | [С](../src_main/dlls/hl2_dll/grenade_scanner.cpp#L23) |
| `sk_wscanner_health` | `0` | Начальное здоровье сканера WScanner | — | [С](../src_main/dlls/hl2_dll/npc_wscanner.cpp#L44) |
| `sk_wscanner_laser_dmg` | `0` | Урон лазера WScanner | — | [С](../src_main/dlls/hl2_dll/npc_wscanner.cpp#L45) |
| `sk_zombie_dmg_both_slash` | `0` | Урон зомби при ударе обеими руками | ? | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L123) |
| `sk_zombie_dmg_one_slash` | `0` | Урон зомби при ударе одной рукой | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L122) |
| `sk_zombie_health` | `0` | Начальное здоровье зомби | — | [С](../src_main/dlls/hl2_dll/npc_zombie.cpp#L21) |
| `sk_zombie_poison_dmg_spit` | `0` | Урон плевка ядовитого зомби | — | [С](../src_main/dlls/hl2_dll/npc_PoisonZombie.cpp#L145) |
| `sk_zombie_poison_health` | `0` | Начальное здоровье ядовитого зомби | — | [С](../src_main/dlls/hl2_dll/npc_PoisonZombie.cpp#L144) |

[К указателю](#указатель)

## Переменные S после sk

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `skill` | `1` | Сложность игры. 1 соответствует лёгкой, 2 обычной, 3 высокой | A | [Д](../src_main/engine/host.cpp#L237) |
| `skin` | `""` | Выбранный вариант текстур игрока | A U | [Д](../src_main/engine/cl_main.cpp#L117) |
| `smoke_trail` | `1` | Дымный след гранаты AR2 | — | [С](../src_main/dlls/hl2_dll/grenade_ar2.cpp#L30) |
| `smoothstairs` | `1` | Сглаживание вертикального движения взгляда на ступенях | R | [К+С](../src_main/game_shared/baseplayer_shared.cpp#L692) |
| `snd_duckattacktime` | `0.25` | Время приглушения фоновых звуков | A | [Д](../src_main/engine/audio/private/snd_dma.cpp#L2412) |
| `snd_duckreleasetime` | `3.0` | Время возврата к обычной громкости | A | [Д](../src_main/engine/audio/private/snd_dma.cpp#L2413) |
| `snd_duckvolume` | `0.4` | Уровень громкости приглушённых звуков | A | [Д](../src_main/engine/audio/private/snd_dma.cpp#L2411) |
| `snd_foliage_db_loss` | `4` | Ослабление звука листвой в децибелах | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L914) |
| `snd_gain` | `1` | Общий множитель усиления звука | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L915) |
| `snd_gain_max` | `1` | Верхняя граница усиления | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L916) |
| `snd_gain_min` | `0.01` | Нижняя граница усиления | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L917) |
| `snd_mixahead` | `0.1` | Запас предварительно смешанного звука в секундах | A | [Д](../src_main/engine/audio/private/snd_dma.cpp#L156) |
| `snd_noextraupdate` | `0` | Отключение дополнительных обновлений звукового микшера | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L145) |
| `snd_profile` | `0` | Профилирование звука. 1 — DSP, 2 — микшер, 3 — загрузка, 4 — всё | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L5300) |
| `snd_refdb` | `60` | Опорный уровень в децибелах для расчёта затухания | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L913) |
| `snd_refdist` | `36` | Опорное расстояние для расчёта затухания | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L912) |
| `snd_show` | `0` | Вывод отладочной информации о звуках | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L146) |
| `snd_showstart` | `0` | Журнал запуска звуков, кроме шагов игрока | — | [Д](../src_main/engine/audio/private/snd_dma.cpp#L919) |
| `snd_surround` | `0` | Режим объёмного звучания | A | [Д](../src_main/engine/audio/private/snd_dma.cpp#L143) |
| `sniperviewdist` | `35` | Порог дистанции при проверке видимости снайпером | — | [С](../src_main/dlls/hl2_dll/proto_sniper.cpp#L40) |
| `soundscape_fadetime` | `3.0` | Длительность перехода между звуковыми окружениями | — | [К](../src_main/cl_dll/c_soundscape.cpp#L33) |
| `strider_ar2_altfire_dmg` | `25` | Урон страйдеру от энергетического шара AR2 | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L47) |
| `strider_pct_height_no_crouch_move` | `90` | Порог высоты в процентах для движения страйдера без приседания | — | [С](../src_main/dlls/hl2_dll/npc_strider.cpp#L56) |
| `suitvolume` | `0.25` | Громкость сообщений костюма | A | [С](../src_main/dlls/game.cpp#L47) |

[К указателю](#указатель)

## Переменные sv

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `sv_accelerate` | `10` | Ускорение при движении по земле | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L19) |
| `sv_aim` | `1` | Режим автоматического прицеливания | A S | [С](../src_main/dlls/player.cpp#L57) |
| `sv_airaccelerate` | `10` | Ускорение в воздухе | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L20) |
| `sv_alltalk` | `0` | Разрешение голосовой связи между командами | — | [С](../src_main/game_shared/voice_gamemgr.cpp#L38) |
| `sv_autojump` | `0` | Экспериментальный автоматический прыжок перед препятствием при быстром движении | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L50) |
| `sv_backspeed` | `0.6` | Коэффициент скорости движения назад | A R | [К+С](../src_main/game_shared/movevars_shared.cpp#L33) |
| `sv_bounce` | `1` | Множитель отскока при столкновениях | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L29) |
| `sv_CacheEncodedEnts` | `1` | Повторное использование закодированных сетевых данных сущностей | S | [Д](../src_main/engine/sv_main.cpp#L108) |
| `sv_cheats` | `1` | Разрешение чит-команд и защищённых настроек на сервере | S | [Д](../src_main/engine/sv_main.cpp#L104) |
| `sv_clienttrace` | `1` | Масштаб области проверки попадания по игроку. 1 соответствует обычному размеру | S | [Д](../src_main/engine/sv_main.cpp#L102) |
| `sv_contact` | `""` | Контактный адрес администратора сервера | S | [Д](../src_main/engine/sv_main.cpp#L90) |
| `sv_debugmanualmode` | `0` | Проверка уведомлений об изменении сетевых данных | — | [Д](../src_main/engine/sv_packedentities.cpp#L24) |
| `sv_debugresponses` | `0` | Подбор реплик NPC. 1 показывает совпадения, 2 добавляет оценки правил | — | [С](../src_main/dlls/AI_ResponseSystem.cpp#L17) |
| `sv_deltaprint` | `0` | Вывод накопленных замеров CalcDelta при включённой sv_deltatime | ? | [Д](../src_main/engine/sv_ents_write.cpp#L31) |
| `sv_deltatime` | `0` | Измерение времени вычисления разности сетевых состояний | ? | [Д](../src_main/engine/sv_ents_write.cpp#L30) |
| `sv_deltatrace` | `0` | Сообщения о создании и удалении сущностей на сервере | — | [Д](../src_main/engine/sv_main.cpp#L110) |
| `sv_edgefriction` | `2` | Трение при движении на краю уступа | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L23) |
| `sv_failuretime` | `0.5` | Время без ответа клиента до приостановки отправки пакетов | — | [Д](../src_main/engine/sv_main.cpp#L93) |
| `sv_filterban` | `1` | Режим IP-фильтра. 1 блокирует перечисленных, 0 допускает только перечисленных | — | [Д](../src_main/engine/sv_filter.cpp#L30) |
| `sv_footsteps` | `1` | Воспроизведение звуков шагов игроков | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L25) |
| `sv_forcepreload` | `0` | Принудительная предварительная загрузка ресурсов сервера | A | [Д](../src_main/engine/sv_precache.cpp#L25) |
| `sv_friction` | `4` | Трение при движении по поверхности | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L28) |
| `sv_fullsendtables` | `0` | Принудительная отправка полных таблиц сетевых свойств | — | [Д](../src_main/engine/host_cmd.cpp#L71) |
| `sv_gravity` | `600` | Ускорение свободного падения в мире | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L14) |
| `sv_hydraTestSpike` | `1` | Тест атаки гидры с пронзанием цели | S | [С](../src_main/dlls/hl2_dll/npc_hydra.cpp#L191) |
| `sv_instancebaselines` | `1` | Базовые сетевые состояния экземпляров для уменьшения трафика | — | [Д](../src_main/engine/sv_packedentities.cpp#L23) |
| `sv_lan` | `0` | Режим локальной сети без публикации на мастер-сервере | — | [Д](../src_main/engine/sv_main.cpp#L106) |
| `sv_language` | `0` | Языковой параметр сервера | — | [Д](../src_main/engine/sv_main.cpp#L97) |
| `sv_logrelay` | `0` | Приём журналов с других машин | — | [Д](../src_main/engine/sv_main.cpp#L96) |
| `sv_maxrate` | `0` | Верхняя граница скорости передачи клиенту, 0 снимает ограничение | S | [Д](../src_main/engine/sv_main.cpp#L95) |
| `sv_maxspeed` | `320` | Серверный предел скорости игрока | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L18) |
| `sv_maxunlag` | `0.5` | Максимальная глубина компенсации сетевой задержки в секундах | — | [С](../src_main/dlls/player_lagcompensation.cpp#L14) |
| `sv_maxupdaterate` | `60` | Верхний предел числа обновлений клиента за секунду | — | [Д](../src_main/engine/sv_main.cpp#L91) |
| `sv_maxvelocity` | `3500` | Предельная скорость баллистического движения по каждой оси | R | [К+С](../src_main/game_shared/movevars_shared.cpp#L30) |
| `sv_mdl44_scene_layers` | `1` | Экспериментальная передача слоёв анимации сцен VCD для MDL 44 | — | [С](../src_main/dlls/baseflex.cpp#L37) |
| `sv_mdl44_sequence_debug` | `0` | Журнал поиска последовательностей анимации MDL 44 на сервере | — | [С](../src_main/dlls/animating.cpp#L31) |
| `sv_minrate` | `0` | Нижняя граница скорости передачи клиенту, 0 снимает ограничение | S | [Д](../src_main/engine/sv_main.cpp#L94) |
| `sv_minupdaterate` | `10` | Минимальная частота обновлений клиента за секунду | — | [Д](../src_main/engine/sv_main.cpp#L92) |
| `sv_netvisdist` | `10000` | Тестовая дистанция сетевой видимости | C | [С](../src_main/dlls/baseentity.cpp#L59) |
| `sv_noclipaccelerate` | `5` | Ускорение в режиме свободного полёта | A R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L16) |
| `sv_noclipspeed` | `2000` | Скорость свободного полёта | A R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L17) |
| `sv_packettrace` | `1` | Подробная трассировка серверных обновлений сущностей | — | [Д](../src_main/engine/sv_main.cpp#L111) |
| `sv_password` | `""` | Пароль для подключения к игровому серверу | S P | [Д](../src_main/engine/sv_main.cpp#L105) |
| `sv_rollangle` | `2` | Максимальный наклон при боковом движении | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L27) |
| `sv_rollspeed` | `200` | Боковая скорость для достижения полного наклона | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L26) |
| `sv_show_crosshair_target` | `0` | Отображение цели под прицелом | — | [С](../src_main/dlls/hl2_dll/hl2_player.cpp#L1288) |
| `sv_showhitboxes` | `-1` | Передача серверных хитбоксов указанной сущности клиенту. Требует значительного трафика | C S | [С](../src_main/dlls/gameinterface.cpp#L94) |
| `sv_skip_gman_intro` | `0` | Пропуск вступления G-Man при новой игре на d1_trainstation_01 | — | [С](../src_main/dlls/logicauto.cpp#L20) |
| `sv_skyname` | `sky_urb01` | Имя набора текстур неба | A R | [К+С](../src_main/game_shared/movevars_shared.cpp#L32) |
| `sv_stepsize` | `18` | Допустимая высота ступени при движении | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L31) |
| `sv_stopspeed` | `100` | Минимальная скорость, используемая при расчёте торможения на земле | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L15) |
| `sv_stressbots` | `0` | Формирование сетевых пакетов для ботов при нагрузочном тесте | S | [Д](../src_main/engine/sv_main.cpp#L107) |
| `sv_suppress_viewpunch` | `0` | Подавление толчков камеры | R | [К+С](../src_main/game_shared/baseplayer_shared.cpp#L654) |
| `sv_thinktimecheck` | `0` | Проверка совпадающих времён обновления сущностей | — | [С](../src_main/game_shared/physics_main_shared.cpp#L1186) |
| `sv_timeout` | `65` | Время без сообщений клиента до отключения в секундах | S | [Д](../src_main/engine/sv_main.cpp#L103) |
| `sv_unlag` | `1` | Серверная компенсация сетевой задержки | S ? | [С](../src_main/dlls/player_lagcompensation.cpp#L13) |
| `sv_unlagpush` | `0.0` | Смещение целевого момента при компенсации задержки | — | [С](../src_main/dlls/player_lagcompensation.cpp#L15) |
| `sv_unlagsamples` | `1` | Число образцов истории для компенсации задержки | — | [С](../src_main/dlls/player_lagcompensation.cpp#L16) |
| `sv_unlockedchapters` | `1` | Номер последней открытой главы. В HL2 глава 9a имеет номер 10, глава 10 — номер 11. Влияет на список глав и фон меню | A | [Д](../src_main/engine/cl_main.cpp#L113), [С](../src_main/dlls/gameinterface.cpp#L935) |
| `sv_VoiceCodec` | `vaudio_miles` | Имя библиотеки голосового кодека | — | [Д](../src_main/engine/sv_main.cpp#L109) |
| `sv_voiceenable` | `1` | Пересылка голосовых сообщений сервером | A S | [Д](../src_main/engine/sv_user.cpp#L35) |
| `sv_wateraccelerate` | `10` | Ускорение при плавании | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L21) |
| `sv_wateramp` | `0` | Амплитуда колебаний воды | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L24) |
| `sv_waterdist` | `12` | Поправка высоты камеры у поверхности воды | R | [К+С](../src_main/game_shared/movevars_shared.cpp#L34) |
| `sv_waterfriction` | `1` | Сопротивление при движении в воде | R S | [К+С](../src_main/game_shared/movevars_shared.cpp#L22) |

[К указателю](#указатель)

## Переменные T-Z

| Переменная | Исходное значение | Назначение | Метки | Код |
| --- | --- | --- | --- | --- |
| `team` | `""` | Выбранная команда игрока | A U | [Д](../src_main/engine/cl_main.cpp#L116) |
| `template_debug` | `0` | Диагностика создания сущностей из шаблонов | — | [С](../src_main/dlls/TemplateEntities.cpp#L26) |
| `texgamma` | `2.2` | Гамма текстур | — | [Д](../src_main/engine/matsys_interface.cpp#L116) |
| `think_limit` | 10 / 20 | Порог времени обновления сущности в мс для вывода предупреждения | R | [К+С](../src_main/game_shared/physics_main_shared.cpp#L26) |
| `thumpfrequency` | `2` | Частота импульсов отпугивателя | — | [С](../src_main/dlls/hl2_dll/weapon_thumper.cpp#L29) |
| `thumpradius` | `512` | Радиус воздействия отпугивателя | — | [С](../src_main/dlls/hl2_dll/weapon_thumper.cpp#L30) |
| `timemode` | `4` (0…4) | Единицы профилирования. 0 — такты, 1 — мкс, 2 — мс, 3 — секунды, 4 — процент кадра | — | [К](../src_main/cl_dll/vgui_measuretimepanel.cpp#L36) |
| `traceline_spin` | `1` | Вращение тестовой линии трассировки | Лок. | [С](../src_main/dlls/testtraceline.cpp#L54) |
| `UseNetworkVars` | `1` | Использование сетевых переменных для сравнительного профилирования | C | [С](../src_main/dlls/gameinterface.cpp#L79) |
| `v_centermove` | `0.15` | Задержка начала автоматического выравнивания взгляда | — | [К](../src_main/cl_dll/view.cpp#L64) |
| `v_centerspeed` | `500` | Скорость автоматического выравнивания взгляда | — | [К](../src_main/cl_dll/view.cpp#L65) |
| `v_ipitch_cycle` | `1` | Частота покачивания взгляда по вертикали | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L151) |
| `v_ipitch_level` | `0.3` | Амплитуда покачивания взгляда по вертикали | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L154) |
| `v_iroll_cycle` | `0.5` | Частота покачивания камеры по крену | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L150) |
| `v_iroll_level` | `0.1` | Амплитуда покачивания камеры по крену | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L153) |
| `v_iyaw_cycle` | `2` | Частота покачивания взгляда по горизонтали | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L149) |
| `v_iyaw_level` | `0.3` | Амплитуда покачивания взгляда по горизонтали | ? | [К](../src_main/game_shared/hl2/basehlcombatweapon_shared.cpp#L152) |
| `v_kickpitch` | `0.6` | Вертикальный толчок камеры при уроне | ? | [К](../src_main/cl_dll/view.cpp#L62) |
| `v_kickroll` | `0.6` | Крен камеры при уроне | ? | [К](../src_main/cl_dll/view.cpp#L61) |
| `v_kicktime` | `0.5` | Длительность толчка камеры | ? | [К](../src_main/cl_dll/view.cpp#L60) |
| `v_rearview` | `0` | Режим зеркала заднего вида | ? | [К](../src_main/cl_dll/view.cpp#L68) |
| `v_split` | `0` | Разделение изображения на две области просмотра | ? | [К](../src_main/cl_dll/view.cpp#L67) |
| `vcollide_axes` | `0` | Отображение осей геометрии столкновений | — | [К](../src_main/cl_dll/c_baseanimating.cpp#L1535), [Д](../src_main/engine/cdll_engine_int.cpp#L89) |
| `vcollide_wireframe` | `0` | Каркасное отображение геометрии столкновений | — | [К](../src_main/cl_dll/c_baseanimating.cpp#L1534), [Д](../src_main/engine/staticpropmgr.cpp#L53) |
| `vgui_drawfocus` | `0` | Вывод имени панели под курсором | — | [Д](../src_main/engine/vgui_int.cpp#L93) |
| `vgui_drawpanel` | `""` | Имя начальной панели для вывода иерархии VGUI | — | [Д](../src_main/engine/vgui_int.cpp#L298) |
| `vgui_drawpopups` | `0` | Список всплывающих панелей. 1 — по иерархии, 2 — по давности использования | — | [Д](../src_main/engine/vgui_int.cpp#L300) |
| `vgui_drawtree` | `0` | Отображение дерева панелей до указанной глубины | — | [Д](../src_main/engine/vgui_int.cpp#L297) |
| `vgui_emulatemouse` | `0` | Эмуляция мыши в VGUI | ? | [Д](../src_main/engine/vgui_int.cpp#L70) |
| `vgui_treestart` | `0` | Начальная глубина вывода дерева VGUI | — | [Д](../src_main/engine/vgui_int.cpp#L299) |
| `viewmodel_fov` | `54` | Угол обзора модели оружия от первого лица | — | [К](../src_main/cl_dll/view.cpp#L72) |
| `violence_ablood` | `1` | Отображение крови пришельцев | — | [Д](../src_main/engine/sv_main.cpp#L99) |
| `violence_agibs` | `1` | Отображение фрагментов тел пришельцев | — | [Д](../src_main/engine/sv_main.cpp#L101) |
| `violence_hblood` | `1` | Отображение крови людей | — | [Д](../src_main/engine/sv_main.cpp#L98) |
| `violence_hgibs` | `1` | Отображение фрагментов человеческих тел | — | [Д](../src_main/engine/sv_main.cpp#L100) |
| `voice_avggain` | `0.5` | Целевое среднее усиление при нормализации голоса | — | [Д](../src_main/engine/audio/private/voice.cpp#L77) |
| `voice_clientdebug` | `0` | Диагностика голосового чата на клиенте | — | [К](../src_main/game_shared/voice_status.cpp#L49) |
| `voice_dsound` | `0` | Использование DirectSound для записи голоса | ? | [Д](../src_main/engine/audio/private/voice.cpp#L76) |
| `voice_enable` | `1` | Голосовая связь на клиенте | A | [Д](../src_main/engine/audio/private/voice.cpp#L90) |
| `voice_fadeouttime` | `0.1` | Длительность затухания речи после отпускания клавиши | — | [Д](../src_main/engine/audio/private/voice.cpp#L82) |
| `voice_forcemicrecord` | `1` | Принудительный выбор микрофона источником записи | A | [Д](../src_main/engine/audio/private/voice.cpp#L94) |
| `voice_inputfromfile` | `0` | Использование voice_input.wav как источника речи | — | [Д](../src_main/engine/host_cmd.cpp#L69) |
| `voice_loopback` | `0` | Возврат собственной речи для проверки звука | — | [Д](../src_main/engine/audio/private/voice.cpp#L81) |
| `voice_maxgain` | `5` | Максимальное автоматическое усиление речи | — | [Д](../src_main/engine/audio/private/voice.cpp#L78) |
| `voice_modenable` | `1` | Голосовая связь в текущем моде | A | [К](../src_main/game_shared/voice_status.cpp#L48) |
| `voice_overdrive` | `2` | Степень приглушения остальных звуков во время речи | — | [Д](../src_main/engine/audio/private/voice_sound_engine_interface.cpp#L135) |
| `voice_overdrivefadetime` | `0.4` | Время перехода к приглушению звуков и обратно | — | [Д](../src_main/engine/audio/private/voice_sound_engine_interface.cpp#L136) |
| `voice_profile` | `0` | Профилирование голосового чата | — | [Д](../src_main/engine/audio/private/voice.cpp#L85) |
| `voice_recordtofile` | `0` | Запись микрофона и декодированной речи в voice_micdata.wav и voice_decompressed.wav | — | [Д](../src_main/engine/host_cmd.cpp#L68) |
| `voice_scale` | `1` | Громкость голосового чата | A | [Д](../src_main/engine/audio/private/voice.cpp#L79) |
| `voice_serverdebug` | `0` | Серверная диагностика голосовой связи | — | [С](../src_main/game_shared/voice_gamemgr.cpp#L34) |
| `voice_showchannels` | `0` | Список активных голосовых каналов | — | [Д](../src_main/engine/audio/private/voice.cpp#L86) |
| `voice_showincoming` | `0` | Диагностика входящих голосовых данных | — | [Д](../src_main/engine/audio/private/voice.cpp#L88) |
| `volume` | `0.7` (0…1) | Общая громкость звука | A | [Д](../src_main/engine/audio/private/snd_dma.cpp#L140) |
| `vprof_dump_spikes` | `0` | Порог FPS для вывода пиков VProf в консоль. 0 отключает | — | [Д](../src_main/engine/vprof_engine.cpp#L30) |
| `vprof_graph` | `0` | График профилировщика VProf | — | [К](../src_main/cl_dll/vgui_VProfGraphPanel.cpp#L39) |
| `vprof_graphheight` | `64` | Высота графика VProf | — | [К](../src_main/cl_dll/vgui_VProfGraphPanel.cpp#L41) |
| `vprof_graphwidth` | `192` | Ширина графика VProf | A | [К](../src_main/cl_dll/vgui_VProfGraphPanel.cpp#L40) |
| `wash_b` | `122` | Синяя составляющая пыли от воздушного потока ротора | ? | [К](../src_main/cl_dll/hl2_hud/c_rotorwash.cpp#L29) |
| `wash_g` | `162` | Зелёная составляющая пыли от ротора | ? | [К](../src_main/cl_dll/hl2_hud/c_rotorwash.cpp#L28) |
| `wash_r` | `180` | Красная составляющая пыли от ротора | ? | [К](../src_main/cl_dll/hl2_hud/c_rotorwash.cpp#L27) |
| `wash_test` | `0` | Проверка эффекта воздушного потока ротора | C | [К](../src_main/cl_dll/hl2_hud/c_rotorwash.cpp#L31) |
| `waterroom_type_l` | `14` | Старый акустический профиль под водой | — | [Д](../src_main/engine/audio/private/snd_dsp.cpp#L6518) |
| `weapon_showproficiency` | `0` | Отладочный вывод навыка владения оружием | — | [С](../src_main/dlls/basecombatweapon.cpp#L46) |
| `zombie_ambushdist` | `16000` | Порог расстояния для поведения зомби в засаде | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L140) |
| `zombie_basemax` | `100` | Максимальная начальная высота стона зомби | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L129) |
| `zombie_basemin` | `100` | Минимальная начальная высота стона зомби | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L128) |
| `zombie_changemax` | `0` | Максимальное изменение высоты стона зомби | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L132) |
| `zombie_changemin` | `0` | Минимальное изменение высоты стона зомби | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L131) |
| `zombie_decaymax` | `0.4` | Максимальная длительность затухания стона | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L138) |
| `zombie_decaymin` | `0.1` | Минимальная длительность затухания стона | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L137) |
| `zombie_stepfreq` | `4` | Частота звуков зомби в зависимости от числа шагов | — | [С](../src_main/dlls/hl2_dll/npc_BaseZombie.cpp#L135) |
| `zoom_sensitivity_ratio` | `1.0` | Множитель чувствительности мыши при приближении вида | — | [К](../src_main/cl_dll/c_baseplayer.cpp#L44) |

[К указателю](#указатель)
