# Сравнения Vulkan

Архив среза `VulkanGfxUpdate` на коммите `7e0e64cf`. Снимки охватывают разные этапы разработки. Подписи и режимы в галереях относятся к моменту съёмки. Актуальные команды запуска приведены в [документации Vulkan](../vulkan.md).

## Галереи

Откройте HTML в браузере. В каждую галерею встроены её изображения.

- [DirectX и Vulkan](screenshots/Vulkan-DirectX.html)
- [Ворота и прозрачность](screenshots/Vulkan-Gates.html)
- [Движение](screenshots/Vulkan-Motion.html)
- [Преломление](screenshots/Vulkan-Refraction.html)
- [Классический и улучшенный Vulkan](screenshots/Vulkan-GfxUpdate.html)
- [FXAA и SSAO](screenshots/Vulkan-FXAA-SSAO.html)
- [Мягкое свечение](screenshots/Vulkan-Bloom.html)

## Файлы и повторная проверка

- [screenshots](screenshots/) содержит 722 TGA, 378 PNG и 7 HTML. Это локальные файлы. Скопируйте папку отдельно при переносе архива на другой компьютер.
- [testscripts](testscripts/) содержит 47 сценариев из `build/hl2/testscripts`. Для повторного запуска скопируйте выбранный сценарий в эту папку и передайте игре `-TestScript имя.vtest`.
- [cfg/vulkan_test.cfg](cfg/vulkan_test.cfg) взят из `build/hl2/cfg`.
- [source](source/) содержит архивные копии скриптов и исходника теста из `src_main/materialsystem/shadervulkan`. Скрипты используют относительные пути. Запускайте их из [исходного каталога проекта](../../src_main/materialsystem/shadervulkan/).
- [manifest.csv](manifest.csv) содержит относительный путь, размер в байтах и SHA-256 каждого из 1 164 скопированных файлов.
