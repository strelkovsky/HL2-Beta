# Hammer из SE2007

Решение `src_main\Hammer.sln` собирает `hammer.exe`, `hammer_dll.dll` и `filesystem_stdio.dll` для Win32. Результат попадает в `build\hammer\<конфигурация>\bin`. Редактор использует интерфейсы Orange Box и свой набор библиотек. Файлы в `build\bin` при сборке игры и редактора не смешиваются.

## Подготовка

Нужны Visual Studio 2022 с MSVC v143, MFC для x86 с поддержкой MBCS, Windows SDK и Python 3.9 или новее. Команды выполняются из корня репозитория в Developer PowerShell для VS 2022.

```powershell
$source = 'D:\Work\Eugenix\Valve\Half Life 2\2007 leak\se2007_src\src_main'
$runtime = 'E:\Projects\HalfLife\Half-Life 2 - The Orange Box\Source 2007 Binaries\bin'
python tools\prepare_hammer.py $source --runtime $runtime
```

Скрипт копирует заголовки, общие исходники и 18 готовых библиотек в `build\hammer\sdk`. Эту копию нужно создать заново после удаления каталога сборки. Для прямой сборки с исходным SDK можно задать переменную окружения `SE2007Root` с путём к его `src_main`. Она имеет приоритет над локальной копией.

Параметр `--runtime` нужен для проверки загрузки. Он копирует `tier0.dll`, `vstdlib.dll` и `parsifal.dll` из Orange Box в оба выходных каталога. Для самой компиляции этот параметр можно опустить.

## Сборка и проверка

```powershell
foreach ($config in 'Debug', 'Release') {
    MSBuild.exe src_main\Hammer.sln /m /t:Rebuild /p:Platform=Win32 /p:Configuration=$config
    if ($LASTEXITCODE) { throw "Ошибка сборки $config" }
    $exe = "build\hammer\$config\bin\hammer.exe"
    $test = Start-Process -FilePath $exe -ArgumentList '-checkmodule' -Wait -PassThru
    if ($test.ExitCode) { throw "Ошибка загрузки $config ($($test.ExitCode))" }
}
```

Ключ `-checkmodule` загружает DLL из каталога программы, получает `Hammer001` через `CreateInterface` и проверяет `QueryInterface`. Код 0 означает успех. Проверка не открывает окно, не подключает материал-систему и не читает карты. Для работы редактора понадобятся совместимые модули движка Orange Box, ресурсы редактора, `GameConfig.txt`, FGD и каталог игры.

## Установка и открытие карт

Закройте Hammer перед обновлением его библиотек. Для чтения GCF требуется Python с пакетом `sourcepp`. В этой сборке он находится в `build\tools\sourcepp`.

```powershell
$env:PYTHONPATH = (Resolve-Path build\tools\sourcepp).Path
$orange = 'E:\Projects\HalfLife\Half-Life 2 - The Orange Box'
python tools\import_orange_box_content.py $orange build\ob_content
python tools\install_hammer.py $orange $source
$root = (Resolve-Path build\hammer\Release).Path
& "$root\bin\hammer.exe" -nologo -game "$root\hl2" "$root\mapsrc\ob_synth_check.vmf"
```

Установщик добавляет библиотеки, шейдеры, ресурсы VGUI, определения объектов и служебные материалы в каталог выбранной конфигурации. По умолчанию используется Release. Для Debug добавьте `--config Debug`. Существующие `GameConfig.txt`, `gameinfo.txt` и карты сохраняются. Если остался старый `gameinfo.txt` с путями беты, перенесите его в резервную копию перед установкой.

Игровые ресурсы загружаются из `build\ob_content`, а служебные ресурсы Orange Box находятся в каталогах `hl2` и `platform` самого редактора. В проверочной карте `ob_synth_check.vmf` размещён Crab Synth на бетонной платформе. Откройте её через Ctrl+O и переключите камеру в текстурный режим клавишей F5. Проверьте модель, материал платформы и три ортографические проекции.

## Запуск карты в игре

В стандартном профиле `GameDir` указывает на каталог редактора `build\hammer\Release\hl2`, `GameExe` — на `build\hl2.exe`, а `BSPDir` — на `build\hl2\maps`. Оставьте `GameDir` редактора для загрузки ресурсов и запуска компиляторов.

При запуске карты [Hammer](../src_main/hammer/runcommands.cpp) подставляет в `$gamedir` полный путь из `GameDir`. В [шаблоне GameInfo](../tools/install_hammer.py) первый путь `"Game" "hl2"` отсчитывается от корня запущенного приложения. Редактор открывает `build\hammer\Release\hl2`, а игра ищет карту в `build\hl2\maps`. Каталог `BSPDir` определяет, куда Hammer копирует BSP.

Если в старом профиле первым стоит `"Game" "|gameinfo_path|."`, замените его в `gameinfo.txt` редактора на `"Game" "hl2"`, а путь `"../../ob_content"` на `"|gameinfo_path|../../../ob_content"`. Конфигурацию самой игры в `build\hl2` менять не нужно.

Если имя мода отличается от имени каталога редактора, в режиме Expert задайте его явно в параметрах `$game_exe`, например `-game hl2 +map $file`.

## Совместимость

- `TokenReader` наследуется от `std::ifstream`. Он и библиотека FGD собираются из исходников одним компилятором для совместимости со стандартной библиотекой v143.
- MFC и CRT линкуются статически. Модули используют общий аллокатор tier0 через `hammer/compat/memoverride.cpp`. В Debug оптимизация отключена и доступны символы, но используется обычная статическая CRT, чтобы формат блоков памяти совпадал с библиотеками Orange Box.
- В поставляемой `bitmap.lib` два объектных файла S3 без поддержки SafeSEH. Для `hammer_dll.dll` отключён SafeSEH. Настройки EXE и игровых проектов не менялись.
