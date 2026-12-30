# TierAppSystems в HL2 Beta

`CTier0AppSystem` … `CTier3AppSystem` — шаблонные базовые классы из SE2007. Они подключают интерфейсы, общие для систем одной DLL, и освобождают их при остановке. Число после `Tier` задаёт набор зависимостей. Версию интерфейса задаёт отдельная строка, например `VMaterialSystem060`.

## Что подключает каждый уровень

Каждый следующий уровень наследует предыдущий. В таблице перечислены дополнения в этой версии движка.

| Класс | Что делает | Исходники |
|---|---|---|
| `CBaseAppSystem<IInterface>` | Даёт реализации методов `IAppSystem` по умолчанию. `Connect` возвращает `true`, `Init` возвращает `INIT_OK`, `QueryInterface` возвращает `NULL`. | [IAppSystem.h](../src_main/public/appframework/IAppSystem.h) |
| `CTier0AppSystem` | Хранит признак основной системы DLL. За него отвечает `IsPrimaryAppSystem()`. | [IAppSystem.h](../src_main/public/appframework/IAppSystem.h) |
| `CTier1AppSystem` | Получает `ICvar` и `IProcessUtils`. Если доступен `g_pCVar`, регистрирует команды и переменные модуля в `Init` и снимает регистрацию в `Shutdown`. Параметр шаблона `ConVarFlag` передаётся в `ConVar_Register`. | [tier1.h](../src_main/public/tier1/tier1.h) · [tier1.cpp](../src_main/tier1/tier1.cpp) |
| `CTier2AppSystem` | Получает файловую систему, MaterialSystem и конфигурацию оборудования. Заполняет `g_pFullFileSystem`, `materials`, `g_pMaterialSystem`, `g_pMaterialSystemHardwareConfig`. | [tier2.h](../src_main/public/tier2/tier2.h) · [tier2.cpp](../src_main/tier2/tier2.cpp) |
| `CTier3AppSystem` | Получает StudioRender, `IDataCache`, `IMDLCache`, интерфейсы VGUI, `IMatSystemSurface` и `IPhysicsCollision`. | [tier3.h](../src_main/public/tier3/tier3.h) · [tier3.cpp](../src_main/tier3/tier3.cpp) |

Функции `ConnectTier*Libraries` запрашивают интерфейсы у переданных фабрик по строкам версий. Они заполняют указатели в текущем модуле. Недоступный интерфейс может остаться равным `NULL` даже после успешного `BaseClass::Connect`. Каждая система проверяет обязательные для неё зависимости сама.

[CMDLCache](../src_main/datacache/mdlcache.cpp) предоставляет `MDLCache004` и `VStudioDataCache005` через один экземпляр в `datacache.dll`. Лаунчер регистрирует оба интерфейса перед [CStudioRenderContext](../src_main/studiorender/studiorendercontext.cpp). Контекст получает `IStudioDataCache` в `Connect`. Движок устанавливает обработчик уведомлений через `ConnectMDLCacheNotify` и снимает его при отключении.

Новый интерфейс контекста имеет версию `VStudioRender039`. В проекте имя `VStudioRender025` уже используется для прежнего интерфейса загрузки моделей. Запрос `VStudioRender038` по-прежнему возвращает исходный интерфейс рендера без методов `IAppSystem`.

## Кто отвечает за запуск

[Системная группа](../src_main/appframework/AppSystemGroup.cpp) загружает DLL и задаёт порядок вызовов. Уровень Tier сам по себе не определяет, какая DLL запускается первой.

1. В `Create` группа регистрирует системы. `ConnectSystems` вызывает их `Connect(factory)` в порядке регистрации. Внутри основной системы Tier3 сначала отрабатывает базовый класс, затем подключаются библиотеки Tier1, Tier2 и Tier3.
2. Между `Connect` и `Init` группа вызывает `PreInit`. Указатель, полученный в `Connect`, уже доступен, но устройство может быть ещё не готово. Например, при ранней настройке путей `GameInfo` нельзя полагаться на результат аппаратного запроса уровня DirectX.
3. `InitSystems` запускает системы в порядке регистрации. После успешного запуска группа передаёт управление в `Main`.
4. При выходе группа вызывает `Shutdown` в обратном порядке, затем `PostShutdown` и `Disconnect`. Библиотеки внутри системы Tier3 отключаются от Tier3 к Tier1. После этого группа выгружает модули.

При неудачном старте группа вызывает `Shutdown` только для систем, завершивших `Init` с `INIT_OK`, и `Disconnect` только для успешно подключённых систем. Если собственный `Connect` или `Init` вернул ошибку после успешного вызова базового класса, сама система должна освободить уже полученные на этом этапе ресурсы.

### Одна основная система на DLL

По умолчанию конструктор принимает `bIsPrimaryAppSystem = true`. Если несколько систем одной DLL используют одни и те же статические библиотеки Tier, только одна из них должна владеть подключением. Остальные передают `false` в конструктор базового класса. Иначе при остановке одной системы другая может потерять общие указатели и регистрацию команд.

У лаунчера и движка свои экземпляры глобальных указателей. Поэтому вызовы `ConnectTier*Libraries` в разных DLL могут быть нужны одновременно. Внутри одной основной системы с базовым классом Tier повторять эти вызовы вручную не требуется.

## Пример запуска игры

- [Лаунчер](../src_main/launcher/launcher.cpp) в `CSourceAppSystemGroup::Create` добавляет `ICvarQuery`, `IMaterialSystem` и `IEngineAPI004`. До `Connect` он выбирает DLL через `SetShaderAPI`. В `PreInit` лаунчер подключает библиотеки Tier для собственного модуля вручную.
- [CMaterialSystem](../src_main/materialsystem/cmaterialsystem.cpp) наследует `CTier2AppSystem<IMaterialSystemInternal>`. После подключения Tier2 он получает интерфейсы выбранного бэкенда и передаёт `ShaderFactory` менеджеру устройства.
- [CEngineAPI](../src_main/engine/sys_dll2.cpp) наследует `CTier3AppSystem<IEngineAPI>`. В `Connect` он вызывает [Shader_Connect(true)](../src_main/engine/gl_shader.cpp), задаёт адаптер и фабрику прокси материалов. Выделенный сервер вызывает `Shader_Connect(false)`.
- [IShaderDeviceMgr](../src_main/public/shaderapi/IShaderDevice.h) наследует `IAppSystem`. Его подключением, инициализацией и остановкой управляет `CMaterialSystem`. Менеджер выбирает адаптер и устанавливает видеорежим. `IShaderDevice` отвечает за окно, задний буфер и показ кадра через `Present`. Команды рендеринга продолжают идти через `ShaderApi022`.
- `materials->ModInit()` и `materials->ModShutdown()` ограничивают время жизни шейдеров конкретного мода. Они вызываются отдельно от общего запуска и остановки MaterialSystem.

Старые лаунчеры 001/002 и некоторые хосты редактора загружают MaterialSystem без регистрации в группе. В этом случае `CEngineAPI` управляет его жизненным циклом сам. Для выделенного сервера с интерфейсом 001 подключение выполняет `CDedicatedServerAPI`.

## Совместимость с рендером Beta

В SE2007 одновременно используются `IShaderDeviceMgr`, `IShaderDevice` и `IShaderAPI`. В этой ветке первые два интерфейса имеют версии `ShaderDeviceMgr001` и `ShaderDevice001`, а команды отрисовки сохраняют версию `ShaderApi022`. Систему материалов и выбранный бэкенд нужно обновлять вместе.

| Операция | Где выполняется |
|---|---|
| Выбор DLL | Лаунчер выбирает DX9 по умолчанию, [Vulkan](vulkan.md) при `-vulkan` или пустой бэкенд при `-noshaderapi`. |
| Адаптеры и видеорежимы | [DX9](../src_main/materialsystem/shaderdx8/shaderdevicedx8.cpp) и [Vulkan](../src_main/materialsystem/shadervulkan/shaderapivulkan.cpp) используют [CShaderDeviceMgrBase](../src_main/materialsystem/shaderdx8/shaderdevicebase.cpp). Он читает и сохраняет в памяти `dxsupport.cfg` до `Disconnect`. [ShaderAPIEmpty](../src_main/materialsystem/shaderempty/shaderapiempty.cpp) реализует оба интерфейса напрямую и не читает этот файл. |
| Установка режима | В SE2007 `CMaterialSystem::SetMode` вызывает `IShaderAPI::SetMode` с `ShaderDeviceInfo_t`. В Beta у `ShaderApi022` другая сигнатура. Поэтому MaterialSystem вызывает `IShaderDeviceMgr::SetMode` и получает из возвращённой фабрики `IShaderAPI`, `IShaderDevice` и `IShaderShadow`. |
| Отрисовка и вывод кадра | Рендерер отправляет геометрию через `IMesh` и `ShaderApi022`. Для вывода кадра MaterialSystem вызывает `IShaderDevice::Present`. |

В DX9 [CShaderAPIDX8](../src_main/materialsystem/shaderdx8/shaderapidx8.cpp) наследует `CShaderDeviceDx8`. Один объект реализует и `IShaderAPI`, и `IShaderDevice`. У Vulkan оба интерфейса реализует `CShaderAPIVulkan`. В каждом случае указатель на нужный интерфейс получают через фабрику.

При преобразовании видеорежима в `ShaderDeviceInfo_t` сохраняются три флага Beta для `-mat_softwaretl`, `-mat_preloadshaders` и `-mat_quitafterpreload`. Они занимают свободные биты структуры и сохраняют её размер в Win32.

Для сведений об адаптере у `IShaderDeviceMgr::GetAdapterInfo` используется структура SE2007 `MaterialAdapterInfo_t`. В старых методах `GetDisplayAdapterInfo` сохранена исходная структура из двух строк по 512 байт под именем `MaterialAdapterInfo060_t`. При пересборке внешнего кода для `VMaterialSystem060` нужно использовать это имя.

**Границы переноса.** Раздельные буферы `IVertexBuffer` и `IIndexBuffer` из SE2007 требуют другой версии интерфейсов мешей. Пока методы их создания и получения возвращают `NULL`. Вызовы компиляции HLSL и создания вершинных и пиксельных шейдеров работают на DX9. Vulkan использует встроенный SPIR-V. Геометрические шейдеры и специальный режим загрузочного экрана Xbox 360 в этой сборке не поддерживаются.

## Где искать причину ошибки

| Симптом | Что проверить |
|---|---|
| Обязательный указатель остался `NULL` | Версию запрошенного интерфейса, порядок `AddSystems`, результат `BaseClass::Connect` и фабрику текущей группы. |
| Команды модуля отсутствуют или регистрируются дважды | Доступность `g_pCVar` в `Init`, признак основной системы DLL и ручные вызовы `ConVar_Register`. |
| Ошибка при повторном запуске | Парность `Init` и `Shutdown`, `Connect` и `Disconnect`, очистку после частичного старта. |
| После обновления не подключается MaterialSystem | Совместимость `materialsystem.dll` с выбранной DLL. Для этого пути запуска нужны `ShaderDeviceMgr001`, `ShaderDevice001` и `ShaderApi022`. |
