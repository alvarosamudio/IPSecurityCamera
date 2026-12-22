# IPSecurityCamera

[![CI](https://github.com/alvarosamudio/IPSecurityCamera/actions/workflows/ci.yml/badge.svg)](https://github.com/alvarosamudio/IPSecurityCamera/actions/workflows/ci.yml)
[![Última versión](https://img.shields.io/github/v/release/alvarosamudio/IPSecurityCamera?label=versi%C3%B3n)](https://github.com/alvarosamudio/IPSecurityCamera/releases/latest)
[![Licencia](https://img.shields.io/github/license/alvarosamudio/IPSecurityCamera?label=licencia)](LICENSE)

Visor de cámaras de seguridad IP para Linux, hecho con **Qt 6** y **DTK 6** (el toolkit de Deepin).
Muestra varias cámaras a la vez en una rejilla, hace capturas y graba vídeo.

<p align="center">
  <img src="resources/icons/ipsecuritycamera.svg" width="128" alt="Logo de IPSecurityCamera">
</p>

## Funciones

- **Cámaras RTSP** (H.264/H.265): la mayoría de cámaras ONVIF y de las tipo XMeye/Hikvision/Dahua.
- **Cámaras MJPEG por HTTP**: cámaras sencillas, ESP32-CAM, mjpg-streamer, apps de móvil como «IP Webcam».
- **Búsqueda ONVIF**: encuentra las cámaras de la red local y obtiene su URL de vídeo.
- **Dos calidades por cámara**: en la rejilla se ve el flujo secundario (baja calidad, menos red y CPU) y en pantalla completa el principal (alta calidad). Grabaciones y capturas siempre en alta calidad.
- **Rejilla adaptable**: cada cámara ocupa un rectángulo con la proporción real de su vídeo (16:9, 4:3…), sin estirarse ni dejar franjas negras. Las columnas se ajustan al ancho de la ventana.
- **Grabación** sin recodificar, así que casi no usa CPU:
  - RTSP → `.mp4` (copia el H.264/H.265 y el audio tal cual, mediante ffmpeg; los paquetes corruptos por cortes de red se descartan sin estropear el archivo).
  - MJPEG → `.mjpeg` (los fotogramas JPEG tal como llegan).
- **Capturas** en JPEG a la resolución completa de la cámara.
- **Pantalla completa** con doble clic sobre una cámara (`Esc` para salir).
- **Reconexión automática** si una cámara se cae.
- **Reiniciar y poner en hora** las cámaras ONVIF desde su ficha.
- **Mover las cámaras PTZ** con las flechas del teclado (ONVIF).
- **Bot de Telegram** para ver capturas, grabar y mover las cámaras desde el móvil.
- **Detección de movimiento** con reconocimiento opcional de **personas y animales**, con aviso y clip de vídeo por Telegram.
- **Resolución detectada** de cada cámara (SD, HD, Full HD, 2K, 4K, 8K), visible en su ficha.
- **Vigilancia en segundo plano** con icono en la bandeja del sistema.
- **Decodificación por hardware o por software**, a elegir en *Preferencias*.
- **Carpetas configurables** para capturas y grabaciones.
- Interfaz en **español** (se elige según el idioma del sistema; en otros idiomas sale en inglés).
- Las cámaras se **recuerdan entre sesiones**.

## Requisitos

Probado en Deepin con Qt 6.8 y DTK 6.7.

Para compilar (Debian/Deepin):

```sh
sudo apt install cmake ninja-build g++ \
    qt6-base-dev qt6-multimedia-dev qt6-svg-dev qt6-tools-dev \
    libdtk6widget-dev libdtk6gui-dev libdtk6core-dev
```

Para ejecutar también hacen falta:

- **ffmpeg**: para grabar cámaras RTSP (`sudo apt install ffmpeg`).
- El plugin FFmpeg de Qt Multimedia, para reproducir RTSP (viene con `libqt6multimedia6` o, según la distribución, en `qt6-ffmpeg-multimedia-plugin`).
- La biblioteca SVG de Qt (`libqt6svg6`), para dibujar los iconos.

## Compilar y ejecutar

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ipsecuritycamera
```

Para instalarla en el sistema (ejecutable, entrada de menú e icono):

```sh
sudo cmake --install build
```

### Integración continua

Cada envío a GitHub construye el `.deb` dentro de un contenedor de **Deepin 25**
con `.github/workflows/Dockerfile`, que instala las dependencias leyéndolas de
`debian/control` (así no hay dos listas que mantener) y, de paso, pasa las
pruebas: `debian/rules` compila con `BUILD_TESTING=ON` y debhelper ejecuta
`ctest`. El paquete queda descargable como artefacto, y las peticiones de
cambios pasan además por `cppcheck`.

**Para publicar una versión basta con añadir una entrada a `debian/changelog`.**
Al subirla a `master`, el flujo `publish.yml` comprueba si esa versión ya está
etiquetada y, si no, compila los paquetes, crea la etiqueta y publica la
versión en GitHub con los `.deb` adjuntos y las notas de esa misma entrada.
Se construye para amd64 y, como extra, para arm64: allí no hay ONNX Runtime,
así que ese paquete sale sin reconocimiento de personas y animales y, si
fallara, la publicación sigue adelante igualmente.

### Crear un paquete .deb

```sh
sudo apt install debhelper dpkg-dev fakeroot
dpkg-buildpackage -us -uc -b
sudo apt install ../ipsecuritycamera_*_amd64.deb
```

El paquete declara sus dependencias solo, así que `apt` instala lo que falte.
Si ONNX Runtime está en una ruta fuera de lo habitual, se le indica con
`EXTRA_CMAKE_FLAGS`:

```sh
EXTRA_CMAKE_FLAGS="-DONNXRUNTIME_INCLUDE_DIR=/ruta/a/onnxruntime" \
  dpkg-buildpackage -us -uc -b
```

Junto al `.deb` se genera un `-dbgsym` con los símbolos de depuración, que
solo hace falta para investigar fallos.

Las pruebas unitarias se compilan por defecto y se ejecutan con:

```sh
ctest --test-dir build --output-on-failure
```

Para no compilarlas: `-DBUILD_TESTING=OFF`.

## Uso

### Añadir una cámara

Haz clic en la ficha **«+»** o usa el menú → *Añadir cámara* (`Ctrl+N`).

**Pestaña Manual.** Si tu marca está en la lista *Marca* (AJCloud/NAV, XMeye, Zmodo, Hikvision, Dahua/Amcrest, Reolink), elígela: rellena puerto, rutas de alta y baja calidad y puerto ONVIF; sólo te queda poner la IP y la contraseña. La forma más rápida es pegar la URL completa en el campo *Host / IP*; el resto de campos se rellena solo:

```
rtsp://usuario:contraseña@192.168.1.20:554/live/ch0
http://192.168.1.30:8080/video
```

También puedes escribir la IP, el puerto, la ruta y las credenciales por separado y elegir el protocolo (*MJPEG por HTTP* o *RTSP*).

**Pestaña Buscar (ONVIF).** Pulsa *Buscar en la red* y elige la cámara: su IP y su puerto ONVIF se rellenan solos. Escribe su usuario y contraseña y pulsa *Añadir*. Se añade **una sola cámara** aunque tenga varios perfiles: el de más resolución queda como alta calidad y el de menos como baja calidad.

Si la búsqueda no la encuentra (otra subred, multicast bloqueado…), escribe tú la IP y el **puerto ONVIF**: el estándar es `80`, pero las cámaras XM/XMeye usan `8899` y otras marcas `8000` u `8080`.

#### Rutas RTSP habituales

La ruta exacta depende del fabricante; si no la conoces, la búsqueda ONVIF te la da.

| Fabricante | Ruta típica |
|---|---|
| XMeye / NAV y genéricas | `/live/ch0` o `/user=admin&password=&channel=1&stream=0.sdp` |
| Hikvision | `/Streaming/Channels/101` |
| Dahua / Amcrest | `/cam/realmonitor?channel=1&subtype=0` |
| Reolink | `/h264Preview_01_main` |
| Zmodo (modelos con RTSP local) | puerto `10554`, `/tcp/av0_0` (baja calidad: `/tcp/av0_1`), usuario `admin` |

Para comprobar una URL fuera de la app:

```sh
ffprobe -rtsp_transport tcp "rtsp://usuario:contraseña@IP:554/ruta"
```

### El menú principal

En la ☰ de la barra de título:

| Acción | Atajo |
|---|---|
| *Añadir cámara…* | `Ctrl+N` |
| *Buscar cámaras (ONVIF)…* — abre el diálogo buscando ya en la red | `Ctrl+F` |
| *Grabar todas* / *Detener todas las grabaciones* | `Ctrl+R` |
| *Captura de todas las cámaras* | `Ctrl+P` |
| *Abrir la carpeta de capturas* y *de grabaciones* | |
| *Quitar todas las cámaras…* (pregunta antes) | |
| *Preferencias…* | `Ctrl+,` |

Lo que no tiene sentido sin cámaras aparece desactivado. *Acerca de*, *Tema* y *Salir* los añade DTK.

### Controles de cada cámara

Pasa el ratón por encima de una cámara para ver los controles:

| Control | Acción |
|---|---|
| ▶ / ⏸ | Reproducir / pausar |
| 📷 | Captura en JPEG |
| ⏺ | Empezar / detener la grabación (aparece la etiqueta roja **● REC**) |
| ⛶ | Pantalla completa (también con doble clic) |
| SD / HD | Cambiar entre baja y alta calidad (sólo si la cámara tiene las dos) |
| ✥ | Mostrar la cruceta para mover la cámara: mantén pulsada una flecha para moverla, suéltala para parar; lupas para el zoom (sólo cámaras con puerto ONVIF) |
| ⚙ | Menú: *Editar cámara…*, *Pantalla completa*, *Poner en hora la cámara*, *Reiniciar cámara…*, *Invertir movimiento* y *Quitar esta cámara…* |
| ✕ | Quitar la cámara (pregunta antes) |

#### Alta y baja calidad

Las cámaras suelen emitir dos flujos: el principal (p. ej. 2304×1296) y uno secundario más ligero (p. ej. 640×360). Si la cámara tiene secundario:

- La ficha de la rejilla muestra la **baja calidad**; se cambia con su botón **SD / HD** de la barra inferior.
- La **pantalla completa** muestra siempre la **alta calidad**.
- Las **grabaciones** y las **capturas** se hacen siempre en alta calidad.

Al añadirla por ONVIF se configura sola. Si la añades a mano, escribe el secundario en el campo *Baja calidad*: basta la ruta (p. ej. `/live/ch1`, con el mismo host, puerto y usuario) o una URL `rtsp://` completa.

#### Mover la cámara (PTZ)

Si la cámara es motorizada y tiene configurado su **puerto ONVIF**, pulsa el botón ✥ de su barra inferior y usa la cruceta (mantén pulsada una flecha para moverla), o pasa el ratón por encima de su ficha (o ábrela en pantalla completa) y usa el teclado:

| Tecla | Movimiento |
|---|---|
| ← → | Girar a izquierda / derecha |
| ↑ ↓ | Inclinar arriba / abajo (dos flechas a la vez = diagonal) |
| `+` `−` (o RePág / AvPág) | Acercar / alejar, si la cámara tiene zoom |

La cámara se mueve mientras mantienes la tecla y se para al soltarla. Por seguridad también se para si el ratón sale de la ficha, si cambias de ventana o si se pierde la conexión (cada orden caduca a los pocos segundos).

**¿Se mueve al revés?** Pasa con las cámaras montadas boca abajo (en el techo) con la imagen girada 180°: la imagen se corrige, pero los motores no. Actívalo en el menú ⚙ de la ficha → *Invertir movimiento (cámara al revés)*. La cámara no informa de esto por ONVIF, así que hay que indicarlo a mano.

#### Reiniciar o poner en hora una cámara

Si la cámara tiene configurado su **puerto ONVIF** (se guarda solo al añadirla por ONVIF; si la añadiste con su URL RTSP, indícalo en *Editar cámara → Puerto ONVIF*, p. ej. `8899` en cámaras XM), el menú ⚙ de su ficha permite:

- **Poner en hora la cámara** con la hora de este PC. Si la cámara usa NTP no se toca (se perdería esa configuración); sólo se informa del desfase.
- **Reiniciar la cámara**, con confirmación previa. El vídeo vuelve solo cuando la cámara termina de arrancar.

Ambas funcionan por ONVIF: si el servicio ONVIF de la cámara está colgado, tampoco responderán y habrá que desenchufarla.

### Vigilar en segundo plano

En el menú → *Preferencias…* puedes marcar **Seguir vigilando en segundo plano al cerrar la ventana**. Con esa opción, al cerrar la ventana la app no termina: sigue grabando, detectando movimiento y atendiendo a Telegram, y deja un icono en la bandeja del sistema.

- **Clic en el icono**: muestra u oculta la ventana.
- **Menú del icono** (clic derecho): *Mostrar ventana*, *Añadir cámara* y *Salir*.
- **Arrancar oculta**: segunda casilla, para que al iniciar sesión no aparezca la ventana.
- Volver a lanzar la app muestra la ventana de la copia que ya está abierta, en lugar de abrir otra.

Sin esa opción (por defecto), cerrar la ventana termina la app como siempre.

> En Deepin, `Alt+F4` no envía un evento de cierre a las aplicaciones DTK: la ventana desaparece pero el programa sigue vivo. Es el comportamiento del escritorio, también sin esta opción. Para cerrar del todo, usa la ✕ de la barra de título o *Salir* en el icono de la bandeja.

### Detección de movimiento

La app analiza los fotogramas que ya recibe, así que funciona aunque la cámara no traiga detección propia. Se activa por cámara en *Editar cámara* → **Detectar movimiento**, con su **sensibilidad** (1 = sólo cambios grandes, 100 = muy sensible).

Cómo funciona, en dos pasos:

1. **Movimiento** (siempre): cada fotograma se reduce a una miniatura en gris y se compara con el anterior. Es muy barato en CPU. Un cambio de luz o el paso a infrarrojos no cuentan como movimiento.
2. **Reconocimiento** (si hay modelo): sólo cuando hay movimiento se ejecuta un modelo que distingue **personas, animales y vehículos**. Así las sombras, las ramas o la lluvia no generan avisos.

En el menú → *Preferencias…* (`Ctrl+,`), pestaña **Movimiento**, se elige:

| Opción | Para qué sirve |
|---|---|
| *Avisar de* | Sólo personas y animales (por defecto), sólo personas, o cualquier movimiento |
| *Espera entre avisos* | Mínimo entre dos avisos de la misma cámara (60 s por defecto) |
| *Enviar el aviso a Telegram* | Manda una foto al instante a las cuentas vinculadas |
| *Adjuntar un clip de vídeo* | Graba y envía además un clip (10 s por defecto) |
| *Modelo de reconocimiento* | Archivo `.onnx` que distingue personas y animales |

Los clips se guardan en `~/Vídeos/IPSecurityCamera/Alertas/`. La ficha muestra una etiqueta azul (**● MOVIMIENTO** o **● PERSONA**) mientras dura.

#### Reconocer personas y animales

Hace falta **ONNX Runtime** y un modelo:

```sh
sudo apt install libonnxruntime-dev        # y volver a compilar la app
mkdir -p ~/.local/share/alvarosamudio/ipsecuritycamera/models
curl -L -o ~/.local/share/alvarosamudio/ipsecuritycamera/models/yolox_tiny.onnx \
  https://github.com/Megvii-BaseDetection/YOLOX/releases/download/0.1.1rc0/yolox_tiny.onnx
```

El modelo recomendado es **YOLOX-tiny** (19 MB, licencia Apache-2.0); `yolox_nano.onnx` (3,5 MB) es unas tres veces más rápido y algo menos preciso. La app coge el modelo de esa carpeta, o el que elijas en Preferencias. **Sin ONNX Runtime la app sigue funcionando**, pero avisa de cualquier movimiento sin distinguir qué lo causó.

El reconocimiento se ejecuta en la CPU y en un hilo aparte: unos 100 ms por análisis con YOLOX-tiny, y sólo cuando hay movimiento.

### Control desde Telegram

La app puede tener su propio bot de Telegram para ver y manejar las cámaras desde el móvil. No necesita servidor ni abrir puertos: la app consulta a Telegram mientras está abierta.

1. En Telegram, abre **@BotFather**, envía `/newbot` y sigue los pasos. Te dará un **token** (algo como `123456789:AA…`).
2. En la app: menú → *Preferencias…* → **Telegram**. Marca *Controlar la app desde Telegram*, pega el token y pulsa **Conectar**.
3. Aparecerá un código. Envía a tu bot `/vincular CÓDIGO`. Sólo las cuentas vinculadas pueden usarlo; cualquier otra persona recibe «bot privado». Cada código sirve para una cuenta y cambia tras 5 intentos fallidos. *Quitar acceso* desvincula a todos.

| Orden | Qué hace |
|---|---|
| `/camaras` | Lista de cámaras con su número y estado (⏺ grabando, 🕹 se puede mover) |
| `/foto` · `/foto 2` | Captura a resolución completa de todas las cámaras o de una |
| `/grabar 1` · `/parar 1` | Empieza o detiene la grabación (el archivo queda en el ordenador) |
| `/mover 1` | Botones ⬅️⬆️⬇️➡️ y zoom en el chat; cada toque mueve un poco la cámara, 📷 envía una captura |

> El bot sólo funciona mientras la app está abierta. El token se guarda en texto plano en el archivo de configuración, como las contraseñas de las cámaras.

### Dónde se guardan los archivos

| Qué | Dónde |
|---|---|
| Capturas | `~/Imágenes/IPSecurityCamera/` por defecto (`~/Pictures/…` según el sistema) |
| Grabaciones | `~/Vídeos/IPSecurityCamera/` por defecto (`~/Videos/…` según el sistema) |
| Clips de aviso | `…/IPSecurityCamera/Alertas/` |
| Configuración y cámaras | `~/.config/alvarosamudio/ipsecuritycamera.conf` |

Las carpetas de capturas y grabaciones se cambian en el menú → *Preferencias…*.

Las grabaciones `.mjpeg` se reproducen con VLC, mpv o ffplay. Para pasarlas a MP4:

```sh
ffmpeg -f mjpeg -i grabacion.mjpeg -c:v libx264 grabacion.mp4
```

> **Aviso:** las contraseñas de las cámaras se guardan **en texto plano** en el archivo de configuración. Además, mientras se graba una cámara RTSP, su URL con credenciales es visible en la lista de procesos (`ps`).

## Problemas comunes

**El vídeo RTSP no se ve y la terminal muestra errores de `vaapi` / `hardware accelerator failed`.**
El driver de vídeo no soporta el perfil H.264 de la cámara. Abre el menú → *Preferencias…*, desmarca *Decodificación de vídeo por hardware* y reinicia la app. También puedes forzarlo al lanzarla:

```sh
QT_FFMPEG_DECODING_HW_DEVICE_TYPES=none ./build/ipsecuritycamera
```

**La búsqueda ONVIF no responde o dice que la cámara no responde.**
Algunos firmwares (sobre todo XMeye) tienen un servicio ONVIF frágil. La app ya lo tiene en cuenta: envía las peticiones de una en una, con cabeceras WS-Addressing, y firma la contraseña con la hora de la cámara (así funciona aunque su reloj vaya desfasado). Aun así, si el servicio ONVIF se queda colgado, el vídeo RTSP sigue funcionando: reinicia la cámara para recuperar ONVIF y, mientras tanto, añádela pegando su URL RTSP.

**El botón de grabar da error en una cámara RTSP.**
Comprueba que `ffmpeg` está instalado (`ffmpeg -version`).

## Estructura del proyecto

```
src/
├── main.cpp               Arranque: DApplication, traducciones, decodificación
├── mainwindow.*           Ventana principal y menú
├── appsettings.*          Preferencias (carpetas, decodificación)
├── camera/                Lógica sin interfaz (biblioteca ipcam_core)
│   ├── cameraconfig.*     Datos de una cámara, URLs y guardado
│   ├── mjpegparser.*      Extrae fotogramas JPEG de un flujo MJPEG
│   ├── mjpegstream.*      Cliente MJPEG en su propio hilo, con reconexión
│   ├── recorder.*         Grabación MJPEG
│   └── rtsprecorder.*     Grabación RTSP a MP4 con ffmpeg
├── onvif/
│   ├── onvifdiscovery.*   Búsqueda WS-Discovery en la red local
│   └── onvifclient.*      Obtiene las URLs RTSP (GetProfiles / GetStreamUri)
├── dialogs/               Diálogos de cámara y de preferencias
└── widgets/               Rejilla, ficha de cámara, vista de vídeo, pantalla completa
resources/                 Logo e iconos SVG
translations/              Archivos .ts de Qt Linguist
tests/                     Pruebas unitarias (Qt Test)
data/                      Entrada .desktop
```

## Estado

Pendiente: publicar el paquete en algún repositorio para poder actualizarlo
con `apt`.

## Licencia

GPL-3.0 o posterior. El texto completo está en [LICENSE](LICENSE).

Los iconos y el logotipo forman parte del proyecto. El modelo de
reconocimiento (YOLOX) no se distribuye con la app: se descarga aparte y
tiene su propia licencia (Apache-2.0).
