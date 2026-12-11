# Лабораторная № 2. Камера и освещение

Вариант 5, базовое задание на оценку 3. Сфера из первой лабораторной содержит 98 вершин и 192 треугольника. Освещение — Блинн–Фонг с одним направленным источником и рассеянным светом.

## Запуск на Windows x64

Распакуйте ZIP и запустите `CameraLightingLab.exe`. Для запуска нужен видеодрайвер с поддержкой Vulkan 1.1 или выше. Шейдеры встроены в приложение. Если окно сразу закрывается, запустите `.\CameraLightingLab.exe` из PowerShell, чтобы прочитать сообщение об ошибке.

Для пересборки в Visual Studio 2022 понадобятся C++ Desktop Development, CMake, Git и Vulkan SDK версии 1.4.321 или новее. Откройте Developer PowerShell в папке с `CMakeLists.txt`.

```powershell
cmake --preset msvc-release -A x64
cmake --build build-release --config Release --parallel
.\build-release\Release\CameraLightingLab.exe
```

Первая сборка скачивает зависимости с GitHub.

## Запуск на Linux

Для сборки нужны компилятор C++20, CMake, Ninja, Git, заголовки X11 и Vulkan SDK с `glslc`.

```sh
cmake --preset release -DGLFW_BUILD_WAYLAND=OFF
cmake --build build-release --parallel
./build-release/CameraLightingLab
```

## Управление

| Раздел окна | Что меняется |
| --- | --- |
| Camera | Положение XYZ, поворот влево и вправо (Yaw), наклон вверх и вниз (Pitch), крен (Roll) и угол обзора |
| Directional light | Азимут и высота направления на свет, его цвет и интенсивность |
| Ambient light | Цвет и интенсивность равномерного рассеянного света |
| Material | Основной цвет сферы, цвет блика и его резкость (Shininess) |
| Reset all | Начальные значения всех настроек |

Для демонстрации поменяйте направление света, выключите прямой свет, затем верните его и сравните маленькое и большое значение Shininess. Чтобы увидеть влияние положения камеры на блик, сдвиньте камеру по X. При необходимости поверните её в сторону центра сферы.

Подробный разбор добавленного кода и вопросы для защиты находятся в `CODE_WALKTHROUGH.md`. Отчёт со снимком приложения — `report.pdf`.
