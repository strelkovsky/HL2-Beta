# Hammer из SE2007

Решение `src_main\Hammer.sln` собирает `hammer.exe` и `hammer_dll.dll` для Win32. Результат попадает в `build\hammer\<конфигурация>\bin`. Редактор использует интерфейсы Orange Box и свой набор библиотек. Файлы в `build\bin` при сборке игры и редактора не смешиваются.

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

## Совместимость

- `TokenReader` наследуется от `std::ifstream`. Он и библиотека FGD собираются из исходников одним компилятором для совместимости со стандартной библиотекой v143.
- MFC и CRT линкуются статически. Старые подмены аллокатора MFC и CRT в проект не включены.
- В поставляемой `bitmap.lib` два объектных файла S3 без поддержки SafeSEH. Для `hammer_dll.dll` отключён SafeSEH. Настройки EXE и игровых проектов не менялись.
