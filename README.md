# Orange Native (Wii U AOT for Android)

**Orange Native** lleva el enfoque de **Peanuts Native** (*Build → Progreso → Play*) a los juegos de **Wii U** en Android (**Android 11 / `minSdk 30` hasta Android 16**, diseñado y probado pensando en dispositivos como **Samsung Galaxy Tab S7 — Snapdragon 865+ / Adreno 650 / Android 13** y teléfonos/handhelds ARM64 modernos).

## Cómo funciona Orange Native
En lugar de compilar todo sobre la marcha mientras juegas, el botón **BUILD** prepara un **Orange Pack** optimizado para tu juego y tu driver GPU antes de abrirlo:
1. **Validación del título** (`.wua`, `.wud`, `.wux` o carpeta `code/content/meta`).
2. **Compilación AOT PowerPC → ARM64 reubicable (`src/OrangeAot/OrangeAotCpu.cpp`):** escanea las funciones PowerPC del `.rpx` (tras aplicar `GamePatch` como el parche FFL de Mario Kart 8), genera código máquina ARM64 independiente de posición (PIC vía `x27`) y guarda `orange_code.bin` para cargarlo en una arena RX contigua al pulsar **PLAY**.
3. **Precompilación AOT de Shaders Latte → SPIR-V + `VkPipelineCache` (`src/OrangeAot/OrangeAotShaders.cpp`):** compila shaders a SPIR-V y precalienta el caché Vulkan de tu driver (**Turnip** o **Sistema**) en modo *headless* antes de jugar.
4. **Interfaz Naranja estilo Peanuts Native (`dev.orangenative.ui`):** biblioteca de portadas con estado **READY · AOT / TAP TO BUILD**, barra de progreso en vivo, configuración de mandos físicos/táctiles, selector de driver **Turnip (`libadrenotools`)**, Graphic Packs, FSR 1 / GSR y soporte de segunda pantalla GamePad.

## Primer juego objetivo: Mario Kart 8
Consulta [`games/000500001010EC00/README.md`](games/000500001010EC00/README.md) para la configuración recomendada (incluyendo datos Mii/FFL de tu `mlc01` legal y driver Mesa Turnip para Adreno 650).

## Compilar el APK

### Opción A — GitHub Actions (recomendada, sin instalar vcpkg en Windows)
Sube este repositorio a GitHub y ejecuta el workflow **Orange Native Android** (`.github/workflows/android_build.yml`): inicializa los submódulos, compila `vcpkg` + `libCemuAndroid.so` y publica `Orange-Native-<version>.apk` como artefacto descargable.

### Opción B — Compilación local
1. Inicializa los submódulos:
   ```bash
   git submodule update --init --recursive
   ```
2. Instala **Android NDK `29.0.14206865`** y **CMake `3.22.1+`** desde Android Studio SDK Manager, con **JDK 21**.
3. Compila desde `src/android/`:
   ```bash
   ./gradlew assembleRelease
   ```

## Regla legal
Este repositorio **nunca** incluye juegos, claves (`keys.txt`), firmware (`mlc01`) ni shaders extraídos. Cada usuario utiliza únicamente sus propios backups legales en su dispositivo.
