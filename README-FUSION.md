# DJI Goggles 3 — G3 Fusion (Lo mejor de Tinkerglass + Raven)

Repositorio unificado para **DJI Goggles 3 (`zv902`, firmware `01.00.1600`, build `38460`)** que reúne en una sola plataforma no destructiva las mejoras de [`tinkerglass`](../tinkerglass) y [`raven`](../raven).

> **Seguridad:** Nunca modifica `/system`. Con `./build-and-try-g3.sh push` todo corre **exclusivamente en RAM** (un reinicio de las gafas deja el firmware 100 % stock). No actualices las DJI Goggles 3 a `01.00.1700`.

---

## Qué incluye esta fusión

### 1. Plataforma base Tinkerglass mejorada
- Supervisor atómico `tgd` con rollback, modo USB WinUSB sin Zadig, enlace protobuf `core.link`, WebUSB PWA y CLI `tg`.
- **Fix BACK boot bypass (Issue `#338`):** requiere doble pulsación o pulsación mantenida ≥ 1 s de BACK para saltar mods (una pulsación corta cerrando un menú de DJI ya no desactiva los mods).
- **Fallback TCP loopback autenticado (`tg_stream.h` / `core.link`, Issue `#336`):** desbloquea streams de panel en Goggles N3 con SELinux Enforcing.
- **`tg_ui_key_or_fd()` nativo en el SDK** para mods de vídeo externos sin parchear el core.

### 2. Mod integrado `analog` (**Fusion Pro** — recomendado para pruebas diarias)
- **Combinador Sparrow2 CP M7 mejorado ([`cp_mrc4.h`](mods/analog/hook/cp_mrc4.h)):** estimación de ruido por antena **M2M4** + resolución de matriz de **covarianza Hermitiana 4×4** + **alineación continua de fase entre bloques** (sin saltos al cambiar antena dominante) + bucle `cp_mrc4_asm` optimizado sin `nop`.
- **AGC predictivo en radio ([`fastgain.h`](mods/analog/view/fastgain.h)):** memoria temporal de picos de 16 ms + control *anti-hunting* por calor (`FG_HEAT_HOLD`) + recuperación acelerada `-6 dB` en caídas profundas.
- **Pipeline RF/CVBS en NEON:** pre-filtro IQ pasabajos de **7 taps a 6 MHz (`iqlp.c`)** + **supresor de impulsos de fase (`phase8_impulses`, +2,5 dB)** + **flywheel H/V cristal-locked (`SYNC.md`)** + `steady_black` + `hold_lost_lines` + filtro temporal.
- **Cero parpadeos de panel ([`pll_trim.h`](mods/analog/view/pll_trim.h)):** ajuste fino continuo de la fracción de 24 bits de `media0_pll` para seguir la deriva de la cámara sin apagar el panel (`output_ctrl(0)`).
- **Integración Goggles 3:** silenciado de radio 2.4 GHz GFSK (`gfsk.c`), caché `clip_poll`, DVR nativo + `movtime`, Quick Bar y Reception HUD.

### 3. Mod externo incluido `mods-external/twotoz_analog` (**Raven QuadFusion mejorado**)
- Exportado desde [`../raven`](../raven) con nuestras mejoras:
  - **Phase-Impulse (`declick=2`)** en NEON + `steady_black` activables por IPC (`set-declick 2` / `set-steady-black 1`).
  - **Pre-filtro IQ simétrico de 5 taps** en el AP M7 (`s2/rk_iq_lpf.h`).
  - **`fsqrt` hardware AArch64** en `rk_smart_color.h` + **`memcpy` NEON 128-bit** en `rk_analogd.c`.
  - **Silenciado 2.4 GHz GFSK** en Goggles 3 (`gfsk_quiet.h`).
- Permite hacer **A/B directo en RAM** entre `analog` (Fusion Pro) y `twotoz_analog` (Raven QuadFusion) sobre las mismas DJI Goggles 3. *(Instala o prueba solo un mod analógico a la vez.)*

---

## Uso rápido con tus DJI Goggles 3 (`01.00.1600`)

```bash
cd /home/beelink/Documentos/dji/g3-fusion

# Compilar el bundle completo para DJI Goggles 3
./build-and-try-g3.sh build

# Compilar con Raven QuadFusion mejorado (mods-external/twotoz_analog)
./build-and-try-g3.sh build-raven

# Habilitar ADB en las gafas conectadas por USB
./build-and-try-g3.sh adb

# Probar Fusion Pro SOLO EN RAM (seguro: reiniciar vuelve a stock)
./build-and-try-g3.sh push

# O probar Raven QuadFusion mejorado SOLO EN RAM
./build-and-try-g3.sh push-raven

# Ejecutar la suite de tests en host
./build-and-try-g3.sh test

# Abrir el instalador WebUSB local
./build-and-try-g3.sh web
```
