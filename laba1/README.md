# Компьютерная графика · Лабораторная № 1
**Вариант 5.** Построить сферу примерно из 100 вершин. Приложение использует C++20, Vulkan, GLFW, Dear ImGui и GLM. Исходный шаблон преподавателя — https://github.com/vladeemerr/vulkan-starter-app (155bdcd).

## Быстрый запуск на Windows x64
Распакуйте весь ZIP и откройте `SphereLab.exe`. Для запуска нужен видеодрайвер с поддержкой Vulkan 1.1 или выше. Шейдеры встроены в EXE. Если окно сразу закрылось, откройте PowerShell в папке проекта и выполните `.\SphereLab.exe`, чтобы увидеть сообщение в консоли.

## Сборка в Visual Studio 2022
Установите рабочую нагрузку «Разработка классических приложений на C++» с CMake, Git и Vulkan SDK версии 1.4.321 или новее. Откройте **Developer PowerShell for VS 2022** в распакованной папке, рядом с CMakeLists.txt. Проверить установку помогут `glslc --version`, `vulkaninfo --summary`, `git --version` и `cmake --version`.

```powershell
cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64
cmake --build build-vs --config Release --parallel
.\build-vs\Release\vulkan-starter-app.exe
```

Первой сборке нужен интернет для загрузки библиотек с GitHub. Если у вас другая версия Visual Studio, выберите её генератор из списка `cmake --help`. Для работы в IDE откройте созданный файл решения в build-vs и назначьте vulkan-starter-app запускаемым проектом.

## Сборка в Linux (X11)
Нужны CMake 3.22+, Git, Ninja, компилятор C++20, заголовки разработки X11, Vulkan SDK (включая glslc) и Vulkan-драйвер.

```sh
cmake -S . -B build -G Ninja -DGLFW_BUILD_WAYLAND=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/vulkan-starter-app
```

## Управление и устройство программы
В сцене одна сфера в перспективной проекции. Потяните мышью с зажатой левой кнопкой за пределами панели, чтобы повернуть сферу. Колесо меняет угол обзора.
В `source/application.cpp` функция `createMesh` строит 8 колец по 12 вершин и добавляет 2 полюса. Функция `render` передаёт матрицу преобразования в вершинный шейдер и рисует 192 треугольника одним вызовом `vkCmdDrawIndexed`. Буфер глубины скрывает задние грани. Исходники шейдеров находятся в `shaders/`, отчёт со снимком приложения — в `report.pdf`.
