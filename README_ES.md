# Dual Dissonance — Plugin VST3 / AU para Guitarra Eléctrica

Plugin de audio en tiempo real diseñado para generar disonancias controlables con **dos voces independientes** (`DOWN` y `UP`) manteniendo siempre la señal original (`DRY`). Ideal antes de amplificadores con distorsión.

---

## Cómo obtener el plugin compilado (sin saber programar)

Este proyecto ya incluye una configuración automática de **GitHub Actions** que compila el plugin en la nube para **Windows (VST3)**, **macOS (AU + VST3 Universal Intel/Apple Silicon)** y **Linux (VST3)**.

### Paso 1: Subir el proyecto a GitHub
1. Crea una cuenta gratuita en [https://github.com](https://github.com) (si no tienes una).
2. Crea un nuevo repositorio (**New repository**), ponle el nombre `DualDissonance`, déjalo público o privado, y pulsa **Create repository**.
3. En la página de tu repositorio nuevo, pulsa **uploading an existing file** (o **Add file → Upload files**).
4. Descomprime el archivo `.zip` que recibiste y sube **todo su contenido** (incluyendo la carpeta oculta `.github` — **muy importante**).
   - *Tip en Windows/Mac:* si tu navegador no muestra la carpeta `.github` al arrastrar, puedes usar **GitHub Desktop** o activar archivos ocultos (`Ctrl + H` en Linux, `Cmd + Shift + .` en Mac) o crear el archivo `.github/workflows/build.yml` desde GitHub directamente.
5. Pulsa **Commit changes**.

### Paso 2: Descargar tu plugin compilado
1. Ve a la pestaña **Actions** de tu repositorio en GitHub.
2. Verás ejecutándose el flujo **Build Dual Dissonance (VST3 / AU)** (tarda ~6–12 minutos la primera vez porque descarga JUCE 8 automáticamente).
3. Cuando aparezcan los checks verdes ✅, entra al workflow terminado y abajo en **Artifacts** descarga el que necesites:
   - **`DualDissonance-Windows-VST3`** → `Dual Dissonance.vst3` (y app Standalone)
   - **`DualDissonance-macOS-VST3-AU`** → `Dual Dissonance.vst3` + `Dual Dissonance.component` (AU) + `.app`
   - **`DualDissonance-Linux-VST3`** → `Dual Dissonance.vst3`

### Paso 3: Instalarlo en tu DAW
Copia el archivo descargado en la carpeta de plugins de tu sistema y vuelve a escanear plugins en tu DAW:

- **Windows (VST3):** `C:\Program Files\Common Files\VST3\`
- **macOS (VST3):** `/Library/Audio/Plug-Ins/VST3/`
- **macOS (AU):** `/Library/Audio/Plug-Ins/Components/`
- **Linux (VST3):** `~/.vst3/`

> **Nota para macOS:** como el binario compilado en la nube no lleva firma de desarrollador de Apple, si macOS avisa que no se puede verificar, abre Terminal una sola vez y ejecuta:
> `xattr -cr "/Library/Audio/Plug-Ins/VST3/Dual Dissonance.vst3"`
> `xattr -cr "/Library/Audio/Plug-Ins/Components/Dual Dissonance.component"`

---

## Controles del plugin

- **DOWN PITCH (izquierda superior):** afinación continua de `0` a `-400¢` (-2 tonos). Doble clic en el display para escribir un valor exacto (p. ej. `-125`).
- **DOWN MIX:** volumen de la voz inferior (`0%–100%`).
- **UP PITCH (derecha superior):** afinación continua de `0` a `+400¢` (+2 tonos). Doble clic para escribir un valor exacto (p. ej. `35`).
- **UP MIX:** volumen de la voz superior (`0%–100%`).
- **MASTER MIX (dial central translúcido):** intensidad general de ambas voces procesadas (`0%–100%`). La señal `DRY` siempre permanece presente y con compensación de ganancia automática de potencia constante (sin bombeo ni limitador agresivo).
- **VELOCIDAD (`RATE`):** velocidad de la modulación unipolar.
  - Haz clic en el icono **`♪`** junto a `VELOCIDAD` para alternar entre **FREE (Hz: `0.05–20 Hz`)** y **SYNC (18 divisiones del tempo del DAW: `1/1`, `1/2`, `1/4`, `1/8`, `1/16`, `1/32`, con puntillo `.` y tresillos `T`)**.
- **PROFUNDIDAD (`AMOUNT`):** desplaza la afinación únicamente entre el pitch configurado y `0¢` (oscilación senoidal unipolar `[0, 1]`, nunca sobrepasa los límites).
- **Selector `D | L | U` (cresta inferior central):**
  - `L` (*Link*): `VELOCIDAD` y `PROFUNDIDAD` mueven ambas voces a la vez.
  - `D` (*Down*): edita **independientemente** la modulación de la voz `DOWN`.
  - `U` (*Up*): edita **independientemente** la modulación de la voz `UP`.
- **`ALIGN DRY` (borde superior izquierdo):** apagado por defecto para latencia `0` al tocar en vivo; actívalo en mezcla/re-amping si quieres retardar `DRY` para minimizar el filtro peine (*comb filtering*) cerca de `0¢`.

---

## Pruebas DSP ya verificadas

El motor C++20 (`Source/DSP/`) fue compilado con `-Wall -Wextra -Werror` y verificado con `Tests/dsp_unit_tests.cpp`:
- Precisión de pitch en guitarra (`82.41 Hz` E2, `220 Hz`, `440 Hz`): error `< 0.2 cents` en todo el rango `±400¢`.
- Modulación unipolar estrictamente acotada entre `basePitch` y `0¢`.
- 18 divisiones rítmicas ordenadas de menor a mayor velocidad y sincronizadas con BPM/PPQ.
- Compensación de ganancia: variación RMS `< 0.12 dB` entre señal limpia y mezcla completa (`100%/100%/100%`).
- Tolerancia a `NaN`/`Inf`, soporte mono/estéreo, cambios de sample rate (`44.1 / 48 / 96 kHz`) y cero asignaciones dinámicas en tiempo real.
