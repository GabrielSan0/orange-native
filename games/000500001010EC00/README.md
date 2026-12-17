# Mario Kart 8 (`000500001010EC00` / `ED00` / `EB00`)

Primer título objetivo oficial de **Orange Native** para Android (probado y optimizado pensando en **Samsung Galaxy Tab S7 — Snapdragon 865+ / Adreno 650 / Android 13**, así como Android 11–16 en general).

## Requisitos de tus archivos legales (fuera del repositorio)
1. **Dump del juego:** `.wua` (recomendado, incluye base + update 4.1/4.2 + DLC en un solo archivo), `.wud`/`.wux` (con `keys.txt`), o carpeta descomprimida (`code/Turbo.rpx`, `content/`, `meta/`).
2. **Datos del sistema Wii U (Mii/FFL y fuentes):**
   - `mlc01/sys/title/0005001b/10056000/` (FFL Mii Resource — necesario para renderizar las cabezas de los Miis en el menú y carreras).
   - `mlc01/sys/title/0005001b/10042000/` (fuentes del sistema Wii U).

## Detalles técnicos clave cubiertos por Orange Native
- **Parche FFL (`ffl_floatArrayEndianSwap_v2`):** aplicado automáticamente por `GamePatch_scan()` antes de la compilación AOT ARM64 de `Turbo.rpx`, preservando los bits NaN que esperan los modelos Mii.
- **Compilación AOT PowerPC → PIC ARM64:** `OrangeAotCpu` escanea `Turbo.rpx` en el botón **Build**, genera código máquina ARM64 independiente de posición (`orange_code.bin`) y lo mapea en una arena RX contigua al iniciar.
- **Shaders Latte → SPIR-V + `VkPipelineCache`:** los shaders GX2 están empaquetados en archivos `.szs` (Yaz0 SARC) / `.bfres` / `.bfsha` / `.gsh`. Durante el **Build** se precompilan a SPIR-V (`_spirv.bin`) y se precalienta el `VkPipelineCache` del driver activo.
- **Recomendación para Galaxy Tab S7 (Adreno 650 / Android 13):** instalar un driver **Mesa Turnip** (`.zip` con `meta.json` + `.so`) desde **Game Profile & GPU Driver** para obtener Vulkan 1.3 completo y texturas BC1–BC5 nativas por hardware.

## Inspección local de shaders en PC (opcional)
Puedes auditar cuántos contenedores GX2 (`Gfx2`) contiene tu copia legal de Mario Kart 8 en PC ejecutando:

```bash
python tools/orange_mk8_scan.py "<ruta a tu carpeta content de MK8>" --out mk8_shader_manifest.tsv
```

*(Nunca subas `mk8_shader_manifest.tsv` ni archivos extraídos del juego a GitHub).*
