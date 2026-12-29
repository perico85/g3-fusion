// Detailed localized module guides shown on /mods for every bundled G3 Fusion module.
import type { Lang } from "./i18n.svelte.ts";

export interface ModuleGuide {
  how: string;
  steps: string[];
  controls?: string;
  note?: string;
}

const ES: Record<string, ModuleGuide> = {
  cockpit_launcher: {
    how: "Lanzador tipo consola que se abre automáticamente al encender las Goggles 3 sobre la interfaz de DJI (nunca si hay un dron O4 armado). Permite personalizar toda la gafa sin PC y acceder a herramientas FPV integradas.",
    steps: [
      "Enciende las gafas: se abre el dashboard en 7 pestañas (Launch, Personalize, Timer, Checks, 5.8G Spectrum, Media, System).",
      "En Personalize cambia en vivo los 14 temas OLED, formas de widgets, 10 fondos oscuros, 9 packs de sonido, 5 melodías de arranque, 12 fuentes OSD HD y Gestos de Cabeza.",
      "Pulsa Fly Digital (O4 / O3) o el botón BACK en cualquier momento para volver al instante a la vista normal de vuelo DJI.",
    ],
    controls: "Joystick ARRIBA/ABAJO navega · IZQUIERDA/DERECHA cambia valor · OK lanza/edita · BACK vuelve al rail o sale a DJI.",
  },
  analog: {
    how: "Receptor analógico 5.8 GHz basado en tinkerglass-mod-analog v0.9.0+ (main) más el registrador CSV de vuelo de G3 Fusion: pesos de 4 antenas medidos por ruido real por antena conj(h)/N_i (CP offload 4× unroll), seguimiento de portadora en señal débil (weak_recovery / follow.c), filtro de impulsos de fase + filtro de canal 6 MHz (+3.1 dB medidos en señal débil), sync flywheel + hold lost lines + filtro temporal, controles en vivo de Brillo/Contraste/Color para 4 cámaras desde la Quick Bar, formato Small 1024×768, disparo DVR desde otros mods (rec-toggle para ELRS Backpack), ajuste fraccional de reloj del panel y registrador CSV en microSD (/G3FUSION/*.CSV). Compatible con Goggles 3 y Goggles N3.",
    steps: [
      "En las gafas ve a Estado → Cambiar aeronave → elige ANALOG (puedes tunear al instante en tu último canal o lanzar un escaneo de banda).",
      "Empuja el joystick hacia ARRIBA sobre el vídeo analógico para abrir la Quick Bar (banda, canal, frecuencia, señal, escaneo y pestaña Picture con brillo/contraste/color para 4 cámaras).",
      "En Más → G3 Fusion → Mods → Analog FPV ajusta en vivo Weak signal recovery (para vuelos al límite), Click filter (Phase impulses), Channel filter, Sync flywheel, CP offload y HUD.",
    ],
    controls: "Compatible con Goggles 3 (01.00.1600) y Goggles N3 (01.00.0900). Permite disparar el DVR desde tu emisora con ELRS Backpack (rec-toggle).",
    note: "No compatible mientras haya un dron O4 armado. Al volver a O4, la radio reinicia con firmware 100 % stock de DJI.",
  },
  pcdisplay: {
    how: "Usa el decodificador hardware VC8000D de las Goggles 3 para mostrar vídeo H.264/HEVC 1080p OLED con tres modos: App Android G3 Fusion Cast SIN CABLES por Wi-Fi 5 GHz (YouTube, navegador, VLC, Plex + auriculares Bluetooth), Modo Cine web USB-C para archivos locales, y Monitor de PC con Head Tracking IMU 100 Hz.",
    steps: [
      "APP ANDROID G3 FUSION CAST (SIN CABLES · YouTube / Navegador + Bluetooth): 1) Descarga e instala G3FusionCast.apk (com.g3fusion.pedritapps) en tu móvil Android. 2) En las Goggles 3 activa Network (Wi-Fi 5 GHz, red G3Fusion) y abre Remote Display (escucha automáticamente en TCP :4175, descubrimiento UDP :4176 y servidor DVR :4178). 3) Conecta tu móvil al Wi-Fi de las gafas, empareja tus cascos Bluetooth al móvil, abre G3 Fusion Cast y pulsa 'Transmitir Pantalla'. 4) Abre YouTube, Chrome, VLC, Stremio o Plex y activa si quieres Cine Virtual 3DoF, Cortina Negra AMOLED o YouTube 3D SBS.",
      "MODO CINE WEB USB-C (archivos locales .mp4/.mkv/.webm): conecta el móvil a las gafas por cable USB-C, abre g3fusion.pedritapps.com en Chrome → Remote Display → Abrir Panel → 'Cinema · Local Video', elige tu película en 2D 1080p o 3D SBS y ajusta el retardo Bluetooth (0–280 ms).",
      "MODO MONITOR PC (simulador / escritorio): descarga G3 Fusion Desktop (Windows/Linux, http://127.0.0.1:4174/) para captura GPU ~13 ms por USB-C o Wi-Fi 5 GHz, perfiles 1-clic (FPV Sim 100 Hz + OpenTrack, Cine 2D, Cine 3D SBS) y gestor DVR microSD — o usa la pestaña 'Desktop Screen Share (PC)' desde el navegador.",
    ],
    controls: "Incluye descubrimiento automático sin escribir IPs, Cine Virtual 3DoF (IMU 100 Hz), Cortina Negra AMOLED (doble toque = pausa), calibrador Bip-Flash de lip-sync Bluetooth y descarga en 1 toque de clips DVR a tu galería.",
    note: "YouTube, Chrome/Brave, VLC, Plex, Stremio, Kodi y juegos funcionan perfectos en G3 Fusion Cast. Solo apps nativas con DRM hardware Widevine L1 estricto (app oficial de Netflix/Prime) muestran pantalla negra por política de seguridad de Android.",
  },
  cinema_player: {
    how: "Reproductor nativo independiente de películas desde tarjeta microSD en las Goggles 3. Demuxea .mp4/.mov/.m4v (H.264 y HEVC) y los decodifica por hardware en el VC8000D directo al plano VIDEO0 en 2D o 3D SBS real.",
    steps: [
      "Copia tus películas H.264 o HEVC (.mp4 / .mov) en las carpetas /Movies, /Cinema o /DCIM/100MEDIA de la tarjeta microSD.",
      "En las gafas abre More → G3 Fusion → Mods → Cinema Player (o desde G3 Boot Launcher).",
      "En Settings elige '2D Cinema' (1920×1080) o '3D SBS (Hardware)' (2560×720 doble panel) y pulsa OK sobre la película.",
    ],
    controls: "Durante la película: OK = Pausa/Reanudar · IZQUIERDA/DERECHA = Saltar ±10 s / ±30 s (al keyframe IDR más cercano) · ARRIBA = Reiniciar · BACK = Salir y restaurar la UI de DJI.",
    note: "Aviso de hardware Goggles 3: las gafas no tienen altavoz ni audio por Bluetooth, así que este reproductor es solo vídeo. Para películas con auriculares Bluetooth usa PC Display → Modo Cine desde tu móvil.",
  },
  head_gestures: {
    how: "Control manos libres por gestos de cabeza leyendo la IMU de las gafas a 100 Hz (core.hub), diseñado para no soltar los sticks mientras vuelas — ahora también con disparo directo de DJI Osmo Action 6 por BLE.",
    steps: [
      "Por defecto usa el modo seguro 'Double gesture' (doble giro rápido) para evitar disparos accidentales al mover la cabeza.",
      "Doble giro a la IZQUIERDA: muestra/oculta el HUD translúcido de telemetría (batería gafas, temp. CPU/RF, ventilador, microSD libre, estado armado y temporizador de vuelo).",
      "Doble giro a la DERECHA (o giro arriba): inicia/detiene el DVR 1080p nativo o selecciona 'Osmo Action 6 REC' para arrancar/parar tu cámara de acción DJI por Bluetooth con confirmación OLED.",
    ],
    controls: "Configura en vivo modo de disparo (Double / Hold 0.6s / Single), ángulo (25°–50°) y acciones (HUD, DVR, Osmo Action 6 REC, Quick Mute, Real View solo desarmado, Consola solo desarmado).",
    note: "Desactívalo en el menú antes de usar el Head Tracking nativo del DJI Avata 2.",
  },
  osmo_action: {
    how: "Control directo por Bluetooth LE de tu DJI Osmo Action 6 (compatible también con Action 4, Action 5 Pro y Osmo 360) desde la radio BLE interna de las DJI Goggles 3 (sockets raw AF_BLUETOOTH HCI + L2CAP ATT CID 4, protocolo DJI R SDK, cero hardware extra en el dron).",
    steps: [
      "Abre Más → G3 Fusion → Mods → Osmo Action 6 y entra en la pestaña 'Scan & Pair'.",
      "Enciende tu Osmo Action 6 cerca de las gafas, pulsa 'Scan Nearby DJI Osmo Cameras (5 s)', selecciónala y acepta el aviso en la pantalla táctil de la cámara (solo la primera vez).",
      "Desde la pestaña 'Control' puedes lanzar REC, despertar la cámara en reposo (Wake-on-BLE WKP), ponerla en reposo o ver batería % y microSD libre — o asigna 'Osmo Action 6 REC' en Head Gestures para grabar con un gesto de cabeza antes de despegar.",
    ],
    controls: "Se conecta por BLE únicamente ~1–2 s al pulsar o hacer el gesto y se desconecta enseguida para mantener limpia la banda de 2.4 GHz en vuelo.",
    note: "Incluye 'Probe Goggles Bluetooth Adapter (hci0)' para diagnosticar el chip Bluetooth Unisoc de las gafas sin tocar /system.",
  },
  realview_wide: {
    how: "Amplía el campo de visión de las cámaras frontales Real View de las Goggles 3 cambiando el sensor a lectura binned 2×2 de ancho completo (de ~39°×22° de serie a ~54°×43° reales centrados y sin parpadeo).",
    steps: [
      "Instala el módulo Real View Wide y abre Más → G3 Fusion → Mods → Real View wide.",
      "Cambia el ajuste Real View de 'stock' a 'wide' (el servicio de cámara se reinicia automáticamente en memoria en ~2 s).",
      "Abre Real View (doble toque en las gafas o gesto de cabeza) para ver el campo de visión ampliado.",
    ],
    controls: "100 % en memoria: volver a 'stock', parar los mods o reiniciar las gafas devuelve el Real View original.",
  },
  themes: {
    how: "Motor de paletas y estilos de widgets en tiempo real (TG_PALETTE_VERSION_STYLED) para la consola de G3 Fusion, Boot Launcher, registros y selectores en Goggles 3 y N3 — y ahora también recolorea en vivo los menús nativos DJI EW11 en Goggles 3 (ajuste 'Theme DJI stock menus').",
    steps: [
      "Elige entre 14 interfaces: Fusion Emerald, Material You, Antigravity, macOS Sequoia, PlayStation PS5, VisionOS Glass, Steam Deck, Raven Crimson, Cyberpunk Neon, Tactical Amber, OLED Pure Black, Arctic Blue, Retro 95 (paneles 3D biselados) y Tinkerglass.",
      "Cambialo al instante desde el panel web en el navegador o directamente en las gafas (Boot Launcher → Personalize o More → G3 Fusion → Mods → UI Themes).",
    ],
    controls: "Sin reiniciar las gafas: los colores, radios de esquina y biseles Retro 95 se aplican en vivo.",
  },
  background: {
    how: "Personaliza el fondo de pantalla en reposo (home) de las Goggles 3 y N3 con 10 fondos oscuros calibrados para OLED o cualquier foto tuya.",
    steps: [
      "Incluye 10 presets oscuros 1920×1080 pensados para mantener alto contraste detrás de los menús DJI (Fusion, Cockpit, Carbon, Cyber, Crimson, Stealth, Aurora, Stars, Contours, tinkerglass).",
      "Desde el panel web en tu móvil o PC puedes subir cualquier foto propia: el navegador la convierte automáticamente a JPEG hardware 4:4:4 compatible con DJI.",
    ],
    controls: "Se cambia en vivo desde el panel web o desde las gafas (Personalize → Wallpaper). Nunca modifica los fondos originales de DJI.",
  },
  sounds: {
    how: "Sustituye los pitidos del zumbador piezoeléctrico de las Goggles 3 con 9 packs de botones, 5 melodías de arranque y control de volumen en vivo.",
    steps: [
      "Elige tu pack de botones (Soft click, Chime, Bubble, Wood, Tick, Fusion, Cyber, Retro, Tactical) con previsualización sonora inmediata.",
      "Activa una de las 5 melodías de inicio (Fusion rise, Raven pulse, Retro power-up, Cockpit ready, Soft chime) y ajusta el volumen entre 10 % y 200 %.",
    ],
    controls: "Cambios en vivo desde G3 Boot Launcher → Personalize o More → G3 Fusion → Mods → Sounds.",
  },
  screencast: {
    how: "Retransmite en directo lo que ves en tus Goggles 3 (vídeo del dron + OSD o cámara limpia) por USB-C o por Wi-Fi a tu ordenador o navegador.",
    steps: [
      "Activa Screen Cast en More → G3 Fusion → Mods → Screen Cast o desde el panel web.",
      "Para espectadores inalámbricos en el campo, activa primero el hotspot 5 GHz en el módulo Network.",
    ],
    controls: "Ideal para que amigos vean tu vuelo en directo en un portátil o móvil sin cables.",
  },
  osd_fonts: {
    how: "Packs de fuentes HD MSP DisplayPort para Betaflight, INAV, ArduPilot y Kiss, además de tipografía de lectura de las gafas.",
    steps: [
      "Selecciona entre 12 fuentes OSD HD (Clarity, Walksnail, Vision, Sneaky, Bold, Retro, etc.) e iconos Betaflight/INAV.",
      "También puedes subir tu propio pack de fuentes .bin/.png desde el panel web.",
    ],
    controls: "Seleccionable desde G3 Boot Launcher → Personalize o desde el panel web.",
  },
  aircraft_list: {
    how: "Oculta de la lista 'Seleccionar aeronave' de DJI los drones que no vuelas para dejar un menú limpio y rápido.",
    steps: [
      "Abre More → G3 Fusion → Mods → Aircraft List y desactiva los modelos que no tengas.",
      "Deja visibles solo tus Air Units (O4, O3, Avata 2) y ANALOG.",
    ],
    controls: "Cambios en vivo, 100 % reversibles.",
  },
  network: {
    how: "Activa un punto de acceso Wi-Fi (2.4 o 5 GHz) en las propias gafas o las conecta a tu red Wi-Fi doméstica.",
    steps: [
      "Abre More → G3 Fusion → Mods → Network y elige modo Hotspot (crea una red Wi-Fi directa desde las gafas) o modo Cliente.",
      "Úsalo junto con Screen Cast inalámbrico o para herramientas de red y futuro casting Wi-Fi.",
    ],
    controls: "Muestra la IP activa y el estado del enlace directamente en la pantalla de Inicio de la consola.",
  },
  kb_headphones: {
    how: "Añade emparejamiento y audio Bluetooth Clásico (A2DP + botones AVRCP) directo a las DJI Goggles 3 para escuchar música, clips del álbum y pitidos en AirPods o auriculares Bluetooth (mod de Kristian-Buriasco, licencia AGPL-3.0-or-later) — con convivencia BLE simultánea para poder controlar la Osmo Action 6 sin cortar la música.",
    steps: [
      "Abre Más → G3 Fusion → Mods → Bluetooth Headphones y entra en 'Add headphones' con tus auriculares en modo emparejamiento.",
      "Empareja tus auriculares una sola vez: a partir de ahí se conectan solos cuando reproduces música en Music Player o un clip con audio en el álbum.",
      "Al conectar un dron O4, el Bluetooth se apaga automáticamente por seguridad en 2.4 GHz para no interferir con el enlace de radio.",
    ],
    controls: "Los botones físicos de los auriculares (Play/Pause, Siguiente, Anterior) controlan Music Player y opcionalmente disparan REC en tu Osmo Action 6.",
  },
  music_player: {
    how: "Reproductor de música FPV desde microSD (/Music) con cajón rápido flotante sobre el vídeo en vivo (Stick Abajo ×2 o Mantener 0,5 s), salida a auriculares Bluetooth (kb_headphones) o audio por cable USB-C sin interferencias 2.4 GHz, e incrustación sin pérdidas (lossless, sin recodificar vídeo) de la canción en tu grabación DVR del DJI O4 o BetaFPV P1 (fpvOS).",
    steps: [
      "Copia canciones (.m4a, .mp3, .aac o .wav) en /Music (o /MUSIC / /Audio) de tu tarjeta microSD.",
      "Sobre la vista de vuelo, pulsa Stick ABAJO ×2 veces rápidas (o mantén ABAJO 0,5 s) para desplegar el cajón flotante G3 Music sin pisar el menú rápido original de DJI (Abajo ×1): elige canción y pulsa OK para reproducir al instante.",
      "Activa 'Embed Song in O4 DVR Video': al terminar de grabar con tu DJI O4, incrusta en segundo plano el tramo exacto que escuchabas en DJI_nnnn_MUSIC.MP4 (copia segura por defecto, o reemplazo atómico configurable).",
      "En 'Headphone AVRCP Button' puedes mapear el botón Anterior (o Play/Pause en pausa) de tus auriculares Bluetooth para iniciar/parar la grabación de tu DJI Osmo Action 6 por BLE simultáneo.",
    ],
    controls: "Cajón rápido: ARRIBA/ABAJO elige canción · OK reproduce/pausa · DERECHA controles rápidos (Pausa, Siguiente, DVR Mix ON/OFF, Bluetooth, App completa) · BACK cierra. También controlable desde Gestos de Cabeza (Music Play/Pause y Music Next Track).",
    note: "Los archivos .m4a, .mp3 y .aac se incrustan directamente dentro del .MP4/.MOV del DVR con copia directa del vídeo H.264/HEVC; los .wav generan un archivo sincronizado DJI_nnnn.WAV.",
  },
  fpvos: {
    how: "Receptor digital HD 5.8 GHz nativo para unidades aéreas fpvOS / Open8030 (BetaFPV P1, Caddx Ascent) usando directamente el DSP Sparrow2 y las 4 antenas internas de tus DJI Goggles 3 (firmware RF bare-metal oficial v0.1.0 de Benedikt Kleiner sin modificar, cero VRX externo y cero cables) — mejorado en G3 Fusion con Quick Bar flotante en vuelo, perfiles 1-clic para BetaFPV P1 y registrador CSV RF en microSD.",
    steps: [
      "Flashea el firmware open-source fpvOS (github.com/gehee/fpvOS) en tu BetaFPV P1 Air Unit (no hace falta comprar el receptor P1 VRX).",
      "En las Goggles 3 abre Más → G3 Fusion → Mods → fpvOS → Pair y pulsa el botón de emparejamiento de la P1 (solo una vez).",
      "Ve a Seleccionar Aeronave y elige FPVOS (al salir o apagar vuelve automáticamente el firmware stock DJI O4).",
      "Pulsa Stick ARRIBA sobre el vídeo en directo para abrir la Quick Bar flotante de G3 Fusion: cambia en vivo entre perfiles P1 (Whoop 720p100 · 20 MHz, HD 1080p60, Max Range 10 MHz, Bench 25 mW), canal, potencia (25–200 mW), ancho de banda y EV.",
    ],
    controls: "Stick ARRIBA = Quick Bar flotante · DVR automático al armar/desarmar (compatible con Music Player para incrustar música) · CSV RF 1 Hz en /G3FUSION/FPVOS_*.CSV.",
    note: "Early Alpha en radio: estable hasta 20 MHz (40 MHz es experimental con microcortes). Las gafas transmiten en 5.8 GHz durante la sesión (lleva siempre las 4 antenas puestas) y en banco usa ventilador en la P1 (deja activo Low power while disarmed 25 mW).",
  },
};

const EN: Record<string, ModuleGuide> = {
  cockpit_launcher: {
    how: "Console-style dashboard that opens automatically once at boot over DJI's UI (never while an O4 aircraft is armed), giving you on-goggle personalization and FPV tools with no PC needed.",
    steps: [
      "Power on your Goggles 3 to land on 7 cockpit tabs: Launch, Personalize, Timer, Checks, 5.8G Spectrum, Media, and System.",
      "Use Personalize to switch all 14 OLED UI themes, widget shapes, 10 dark wallpapers, 9 sound packs, 5 boot chimes, 12 HD OSD fonts, and Head Gestures live.",
      "Select Fly Digital (O4 / O3) or press BACK anytime to jump straight back to DJI's stock flight view.",
    ],
    controls: "Joystick UP/DOWN navigates · LEFT/RIGHT changes values · OK launches/toggles · BACK returns to rail or exits to DJI.",
  },
  analog: {
    how: "5.8 GHz 4-antenna analog receiver built on upstream tinkerglass-mod-analog main (v0.9.0+) plus G3 Fusion's microSD CSV flight telemetry logger: real per-antenna noise-weighted MRC (conj(h)/N_i, 4x unrolled CP offload), weak-signal FM carrier tracking (weak_recovery / follow.c), phase-impulse click filter + 6 MHz channel filter (+3.1 dB measured on weak links), sync flywheel + lost-line hold + temporal filter, live Quick Bar Picture controls (brightness/contrast/colour for 4 cameras), Small 1024×768 shape, external DVR trigger (rec-toggle for ELRS Backpack), fractional panel clock trim, and /G3FUSION/*.CSV flight logs. Supports Goggles 3 & Goggles N3.",
    steps: [
      "On the goggles go to Status → Switch Aircraft → select ANALOG (opens straight on your last channel, or trigger a band scan).",
      "Push joystick UP over live analog video to open the Quick Bar (band, channel, frequency, signal bars, band scan, and Picture brightness/contrast/colour for 4 cameras).",
      "Tune live settings (Weak signal recovery, Phase impulses click filter, Channel filter, Sync flywheel, CP offload & HUD) in More → G3 Fusion → Mods → Analog FPV.",
    ],
    controls: "Supports DJI Goggles 3 (01.00.1600) and Goggles N3 (01.00.0900). Supports external DVR trigger (rec-toggle) from ELRS Backpack.",
    note: "Refused while an O4 aircraft is armed. Switching back to O4 restarts the radio with 100% stock DJI firmware.",
  },
  pcdisplay: {
    how: "Hardware-decoded VC8000D 1080p OLED display over 5 GHz Wi-Fi or USB-C with three modes: G3 Fusion Cast Android APK (wireless YouTube/browser/VLC/Plex mirroring WITH Bluetooth earbuds on your phone), WebUSB Local Movie Cinema Mode, and Desktop PC Monitor with 100 Hz IMU head tracking.",
    steps: [
      "G3 FUSION CAST ANDROID APK (WIRELESS 5 GHz · YouTube / Browser + Bluetooth): 1) Download & install G3FusionCast.apk (com.g3fusion.pedritapps) on your Android phone. 2) On Goggles 3 switch on Network (5 GHz hotspot G3Fusion) and launch Remote Display (listens on TCP :4175, UDP :4176 discovery & HTTP :4178 DVR server). 3) Join the goggles Wi-Fi, pair Bluetooth earbuds to your phone, tap 'Transmitir Pantalla' and open YouTube, Chrome, VLC, Plex or Stremio.",
      "WEBUSB PHONE CINEMA MODE (local files): plug your phone via USB-C, open g3fusion.pedritapps.com in Android Chrome → Connect → Remote Display → Open Panel → 'Cinema · Local Video', pick any .mp4/.mkv/.webm in 2D 1080p or 3D SBS with 0–280 ms Bluetooth lip-sync.",
      "DESKTOP PC MONITOR (sims / desktop): run G3 Fusion Desktop (Windows/Linux, http://127.0.0.1:4174/) for ~13 ms GPU capture over USB-C or 5 GHz Wi-Fi, 1-click presets (100 Hz FPV Sim + OpenTrack, 2D/3D SBS Cinema) & microSD DVR downloads — or use 'Desktop Screen Share (PC)' in Chrome.",
    ],
    controls: "G3 Fusion Cast adds 3DoF Vision-Pro floating cinema, AMOLED Black Curtain battery saver, 5s Beep-Flash Bluetooth lip-sync calibrator, double-nod Play/Pause, live FPV spectator viewer & 1-tap DVR download to Gallery.",
    note: "YouTube, browsers, VLC, Plex, Stremio, Kodi & games mirror cleanly; only strict Widevine L1 DRM apps (official Netflix/Prime apps) black-screen under Android MediaProjection.",
  },
  cinema_player: {
    how: "Standalone microSD movie player for Goggles 3. Demuxes .mp4/.mov/.m4v (H.264 & HEVC) natively and feeds the VC8000D hardware decoder straight to VIDEO0 in 2D Cinema or hardware 3D SBS.",
    steps: [
      "Copy H.264 or HEVC movies (.mp4 / .mov) to /Movies, /Cinema, or /DCIM/100MEDIA on your microSD card.",
      "Open More → G3 Fusion → Mods → Cinema Player (or launch from G3 Boot Launcher).",
      "Choose '2D Cinema' (1920×1080) or '3D SBS (Hardware)' (2560×720 dual-VOP) in Settings, then press OK on a movie.",
    ],
    controls: "In-movie controls: OK = Pause/Play · LEFT/RIGHT = Seek ±10 s / ±30 s (nearest IDR keyframe) · UP = Restart · BACK = Exit & restore DJI UI.",
    note: "Goggles 3 hardware note: no speaker or Bluetooth audio output exists on G3, so microSD playback is video-only. For Bluetooth earbud audio, use PC Display → Phone Cinema Mode from your phone.",
  },
  head_gestures: {
    how: "Hands-free cockpit controls driven by the goggles' 100 Hz IMU (core.hub) so you never have to take your thumbs off the sticks — now including direct DJI Osmo Action 6 BLE REC triggering.",
    steps: [
      "Defaults to safe 'Double gesture' mode to prevent false triggers during normal flying.",
      "Double turn LEFT: toggles a translucent theme-aware Telemetry HUD (goggles battery, CPU/RF thermals, fan RPM, microSD free space, armed state & flight timer).",
      "Double turn RIGHT (or Tilt Up): toggles native 1080p DVR recording, or select 'Osmo Action 6 REC' to start/stop your paired DJI action camera over BLE with live OLED toast feedback.",
    ],
    controls: "Live settings for trigger mode (Double / Hold 0.6s / Single), threshold angle (25°–50°), Osmo Action 6 REC, Quick Mute, Real View (disarmed only), and Open Console (disarmed only).",
    note: "Toggle off before using DJI Avata 2 native Head Tracking.",
  },
  osmo_action: {
    how: "Direct Bluetooth LE control of DJI Osmo Action 6 (also compatible with Action 4, Action 5 Pro, and Osmo 360) from the DJI Goggles 3 built-in BLE radio using raw Linux AF_BLUETOOTH sockets (HCI + L2CAP ATT CID 4) and the DJI R SDK protocol — zero extra hardware on the drone.",
    steps: [
      "Open More → G3 Fusion → Mods → Osmo Action 6 and switch to the 'Scan & Pair' tab.",
      "Power on your Osmo Action 6 nearby, run 'Scan Nearby DJI Osmo Cameras (5 s)', pick your camera, and tap Accept on the camera touchscreen (one-time pairing).",
      "Trigger Start/Stop REC, Wake-on-BLE (WKP), Sleep, or read live Battery % / microSD free space — or assign 'Osmo Action 6 REC' inside Head Gestures for hands-free recording before takeoff.",
    ],
    controls: "Connects over BLE for only ~1–2 s per command and immediately disconnects so 2.4 GHz stays quiet in flight.",
    note: "Includes a read-only 'Probe Goggles Bluetooth Adapter (hci0)' tool to check the Unisoc Bluetooth stack safely.",
  },
  realview_wide: {
    how: "Expands the Goggles 3 front passthrough cameras from DJI's cropped ~39°×22° center window to a full-width 2×2 binned ~54°×43° Real View with centered display crop and zero flicker.",
    steps: [
      "Install Real View Wide and open More → G3 Fusion → Mods → Real View wide.",
      "Switch the Real View setting from 'stock' to 'wide' (restarts the camera service in memory cleanly).",
      "Open Real View via double-tap or Head Gestures to see the wider field of view.",
    ],
    controls: "100% in-memory: switching back to 'stock', stopping mods, or power-cycling restores stock Real View.",
  },
  themes: {
    how: "Live OLED UI color palette & widget shape engine (TG_PALETTE_VERSION_STYLED) for G3 Fusion Console, Boot Launcher, Logs, and menus on Goggles 3 & N3 — plus live EW11 native DJI stock menu theming on Goggles 3 ('Theme DJI stock menus' toggle).",
    steps: [
      "Pick from 14 interfaces: Fusion Emerald, Material You, Antigravity, macOS Sequoia, PlayStation PS5, VisionOS Glass, Steam Deck, Raven Crimson, Cyberpunk Neon, Tactical Amber, OLED Pure Black, Arctic Blue, Retro 95 (3D bevels), and stock Tinkerglass.",
      "Switch live from the browser Web Panel or directly on the goggles (Boot Launcher → Personalize).",
    ],
    controls: "Applies immediately with zero restart.",
  },
  background: {
    how: "Customize the idle home wallpaper on Goggles 3 & N3 with 10 OLED-calibrated dark presets or any photo uploaded from your phone/PC.",
    steps: [
      "Ships 10 dark 1920×1080 wallpapers tuned for high menu readability (Fusion, Cockpit, Carbon, Cyber, Crimson, Stealth, Aurora, Stars, Contours, tinkerglass).",
      "Upload any custom photo from the Web Panel — converted in-browser to strict DJI hardware-JPEG 4:4:4 format.",
    ],
    controls: "Live switching from Web Panel or on-goggle Personalize tab. Stock DJI wallpapers remain untouched.",
  },
  sounds: {
    how: "Customizes the Goggles 3 piezo buzzer with 9 button sound packs, 5 async startup melodies, and live 10–200% volume scaling.",
    steps: [
      "Pick any button sound pack (Soft click, Chime, Bubble, Wood, Tick, Fusion, Cyber, Retro, Tactical) with instant audio preview.",
      "Choose a startup boot chime (Fusion rise, Raven pulse, Retro power-up, Cockpit ready, Soft chime) and volume.",
    ],
    controls: "Applies live from G3 Boot Launcher → Personalize or More → G3 Fusion → Mods → Sounds.",
  },
  screencast: {
    how: "Streams live goggles video (drone feed + OSD or clean camera) over USB-C or Wi-Fi to a PC or web browser.",
    steps: [
      "Start Screen Cast from More → G3 Fusion → Mods → Screen Cast or the Web Panel.",
      "Combine with the Network module's 5 GHz hotspot for wireless spectator viewing at the field.",
    ],
    controls: "Zero extra receivers needed for spectators.",
  },
  osd_fonts: {
    how: "HD MSP DisplayPort OSD font packs for Betaflight, INAV, ArduPilot, and Kiss plus goggles readout font selection.",
    steps: [
      "Pick from 12 HD OSD font packs (Clarity, Walksnail, Vision, Sneaky, Bold, Retro, etc.) and icon sets.",
      "Upload your own custom font packs directly from the browser Web Panel.",
    ],
    controls: "Switch directly on the goggles via Boot Launcher → Personalize or the Web Panel.",
  },
  aircraft_list: {
    how: "Hides aircraft models you do not fly from DJI's Select Aircraft menu to keep switching fast and uncluttered.",
    steps: [
      "Open More → G3 Fusion → Mods → Aircraft List and uncheck models you don't own.",
      "Keep only your active digital drones and ANALOG visible.",
    ],
    controls: "Live toggles, 100% reversible.",
  },
  network: {
    how: "Creates a 2.4/5 GHz Wi-Fi hotspot directly on the goggles or joins an existing Wi-Fi network.",
    steps: [
      "Open More → G3 Fusion → Mods → Network to enable Hotspot or Client mode.",
      "Use for wireless Screen Cast, network debugging, and wireless casting.",
    ],
    controls: "Displays live IP address and link state right on the Console Home screen.",
  },
  kb_headphones: {
    how: "Adds direct Bluetooth Classic A2DP audio & AVRCP button controls to DJI Goggles 3 for AirPods and Bluetooth earbuds (by Kristian-Buriasco, AGPL-3.0-or-later) — enhanced in G3 Fusion with simultaneous BLE coexistence so Osmo Action 6 REC commands work while headphones stay connected.",
    steps: [
      "Open More → G3 Fusion → Mods → Bluetooth Headphones and pick 'Add headphones' while your earbuds are in pairing mode.",
      "Pair once: headphones auto-connect whenever Music Player starts or DJI's Album plays a clip with audio.",
      "For 2.4 GHz RF flight safety, Bluetooth automatically shuts off when an O4 drone links.",
    ],
    controls: "Earbud Play/Pause/Next/Prev buttons control Music Player and can optionally trigger DJI Osmo Action 6 REC.",
  },
  music_player: {
    how: "FPV microSD music player (/Music) with a floating Quick Music Drawer over live flight (Joystick Down ×2 or Hold 0.5 s), Bluetooth Headphones (kb_headphones) & zero-interference USB-C ALSA audio output, plus lossless O4 DVR MP4/MOV soundtrack embedding (zero video re-encoding).",
    steps: [
      "Copy .m4a, .mp3, .aac, or .wav songs into /Music (or /MUSIC / /Audio) on your microSD card.",
      "Over live FPV, double-tap Joystick DOWN (or hold DOWN 0.5 s) to summon the translucent G3 Music Quick Drawer while preserving DJI's stock Down ×1 shortcut bar — pick a song and press OK to play immediately.",
      "With 'Embed Song in O4 DVR Video' enabled, stopping DVR automatically muxes the exact played song segment into DJI_nnnn_MUSIC.MP4 off-thread (safe copy by default, or optional atomic in-place replace).",
      "Optionally map your Bluetooth headphones' Prev (or Play/Pause when paused) button to start/stop your paired DJI Osmo Action 6 over simultaneous BLE.",
    ],
    controls: "Quick Drawer: UP/DOWN browse A–Z · OK play/pause · RIGHT quick actions (Pause, Next, DVR Mix, Bluetooth, Full App) · BACK dismiss. Also supports Head Gestures (Music Play/Pause & Next Track).",
    note: ".m4a, .mp3 and .aac embed losslessly straight into the DVR .MP4/.MOV (bit-for-bit H.264/HEVC video copy); .wav tracks write a synchronized DJI_nnnn.WAV sidecar.",
  },
  fpvos: {
    how: "Native 5.8 GHz digital HD receiver for fpvOS / Open8030 air units (BetaFPV P1, Caddx Ascent) running Benedikt Kleiner's unmodified v0.1.0 Sparrow2 DSP firmware directly on DJI Goggles 3's internal 4-antenna radio (zero external VRX, zero cables, up to 720p 100 fps / 1080p 60 fps HEVC + Betaflight HD OSD + microSD DVR) — enhanced in G3 Fusion with an in-flight Quick Bar, 1-click BetaFPV P1 presets, and a 1 Hz microSD RF CSV logger.",
    steps: [
      "Flash open-source fpvOS (github.com/gehee/fpvOS) onto your BetaFPV P1 Air Unit (no P1 VRX module required).",
      "On Goggles 3 go to More → G3 Fusion → Mods → fpvOS → Pair and press the P1's pairing button (one-time setup).",
      "In DJI's Select Aircraft menu choose FPVOS (leaving or power-cycling restores stock DJI O4 radio firmware automatically).",
      "Push Joystick UP over live video to summon G3 Fusion's floating Quick Bar: switch 1-click BetaFPV P1 presets (Whoop 720p100, HD 1080p60, Max Range 10M, Bench 25 mW), channel, TX power (25–200 mW), bandwidth, and camera EV live.",
    ],
    controls: "Joystick UP = Floating Quick Bar · Auto DVR on arm/disarm (compatible with Music Player soundtrack muxing) · 1 Hz RF CSV logs in /G3FUSION/FPVOS_*.CSV.",
    note: "Early Alpha RF: solid up to 20 MHz (40 MHz is experimental). Goggles transmit on 5.8 GHz during a session (keep all antennas attached); use a desk fan when configuring the P1 on the bench.",
  },
};

export function getModuleGuide(id: string, lang: Lang): ModuleGuide | null {
  const dict = lang === "es" ? ES : EN;
  return dict[id] ?? EN[id] ?? null;
}
