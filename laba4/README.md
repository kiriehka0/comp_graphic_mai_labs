# Лабораторная № 4. Наложение теней

Вариант № 5, базовое задание. Vulkan, GLFW и Dear ImGui.

## Запуск в Windows x64

Распакуйте архив целиком и запустите `ShadowMappingLab.exe`. Требуется видеодрайвер с Vulkan 1.3 с поддержкой Dynamic Rendering. Папку `assets` держите рядом с программой. При ошибке запуска запустите `.\ShadowMappingLab.exe` в PowerShell, чтобы увидеть сообщение.

## Сборка в Visual Studio 2022

Потребуются рабочая нагрузка «Разработка классических приложений на C++», Git и Vulkan SDK 1.4.321 или новее с компилятором шейдеров `glslc`. Команды выполняются в Developer PowerShell рядом с `CMakeLists.txt`.

```powershell
cmake --preset msvc-release -A x64
cmake --build build-release --config Release --parallel
.\build-release\Release\ShadowMappingLab.exe
```

Первая сборка загружает зависимости с GitHub. CMake копирует PNG рядом с собранной программой.

## Сборка в Linux

Потребуются CMake, Ninja, Git, компилятор C++20, заголовки X11 и Vulkan SDK с `glslc`.

```sh
cmake --preset release -DGLFW_BUILD_WAYLAND=OFF
cmake --build build-release --parallel
./build-release/ShadowMappingLab
```

## Демонстрация

На сферу наложено фото кота из `assets/sphere.png`. В Directional light меняйте Azimuth и Elevation. Тень сферы будет перемещаться по полу. В Shadow map меняйте Ortho half-size, чтобы увидеть границы покрытия карты. Depth bias и Slope bias меняют смещение глубины при её записи. Reset all восстанавливает начальное состояние. В `CODE_WALKTHROUGH.md` разобраны оба прохода отрисовки.

В `report.pdf` есть краткий отчёт и снимок работающего приложения.
