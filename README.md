# Analizador de Red Electrica (ESP32 + TFT + SCADA + MQTT)

Sistema de monitoreo y simulacion de parametros electricos basado en ESP32 con pantalla TFT SPI de 240x320, simulador SCADA web sincronizado por USB y publicacion de datos por MQTT hacia Node-RED.

## Arquitectura del sistema

```text
scada_simulador.html (PC / Web Serial USB)
        |
        v  (115200 baudios: V,I,P,E,ESTADO)
ESP32 + Pantalla TFT ILI9341 (Vista unica en tiempo real)
        |
        v  (WiFi / MQTT puerto 1883)
Broker Mosquitto -> Node-RED
```

## Hardware utilizado

- Placa ESP32 DevKit / NodeMCU-32S.
- Pantalla TFT 240x320 SPI con controlador ILI9341 (modulo tactil XPT2046; pines tactiles no utilizados).
- Cable USB de datos.

### Conexionado de la pantalla TFT

| Pin TFT | Pin ESP32 | Notas |
| :--- | :--- | :--- |
| VCC | 5V (VIN) | Alimentacion del regulador interno de la placa |
| GND | GND | Masa comun |
| CS | GPIO 5 | Chip Select (VSPI) |
| RESET | GPIO 4 | Reset por software |
| DC | GPIO 2 | Data/Command |
| SDI (MOSI) | GPIO 23 | Datos SPI |
| SCK | GPIO 18 | Reloj SPI |
| LED | 3.3V | Retroiluminacion |
| SDO (MISO) | GPIO 19 | Opcional |

Nota: si al grabar el codigo en el ESP32 ocurre un error de conexion, desconectar momentaneamente el pin `DC` (GPIO 2) durante la carga y volver a conectarlo al finalizar.

## Requisitos de software

- Visual Studio Code con extension PlatformIO.
- Google Chrome o Microsoft Edge (requerido para la API Web Serial).
- Broker MQTT (ej. Mosquitto) y Node-RED para visualizacion remota.

### Librerias de PlatformIO

Se instalan automaticamente mediante `platformio.ini`:

- `bodmer/TFT_eSPI @ ^2.5.43`
- `knolleary/PubSubClient @ ^2.8`

## Configuracion y puesta en marcha

1. Abrir el proyecto en PlatformIO.
2. En `src/main.cpp`, configurar las credenciales de red y la IP del broker MQTT:
   ```cpp
   const char* ssid = "TU_WIFI";
   const char* password = "TU_PASSWORD";
   const char* mqtt_server = "10.0.0.74";
   ```
3. Verificar en `platformio.ini` que el puerto `upload_port` coincida con el COM asignado al ESP32 y que los `build_flags` incluyan `-D TFT_DC=2` y `-D TFT_RST=4`.
4. Ejecutar **Clean** y luego **Upload** para compilar y subir el firmware al ESP32.

Al encender, la pantalla mostrara el estado `ESPERANDO SIMULADOR` y dos indicadores en el encabezado para el estado de WiFi (izquierda) y MQTT (derecha).

## Uso del simulador SCADA

1. Cerrar el Monitor Serie de PlatformIO para liberar el puerto COM.
2. Abrir el archivo `scada_simulador.html` en Google Chrome o Microsoft Edge.
3. Hacer clic en **Conectar ESP32 (USB)** y seleccionar el puerto COM correspondiente.
4. Una vez conectado, el indicador en la pantalla del ESP32 pasara de `USB` a `SYNC`.

### Modos de simulacion disponibles

- **Normal:** tension y corriente dentro de parametros nominales.
- **Sobretension:** valores por encima de 235 V (alerta critica).
- **Sobrecarga:** corriente por encima de 12 A (alerta critica).
- **Corte de Luz:** tension y corriente en 0.
- **Manual:** control directo de tension (0 a 260 V) y corriente (0 a 20 A) mediante deslizadores.

### Protocolo serie (USB)

El simulador envia una linea cada 1 segundo a `115200` baudios con el siguiente formato CSV:

```text
VOLTAJE,CORRIENTE,POTENCIA_W,ENERGIA_KWH,ESTADO\n
```

## Integracion MQTT y Node-RED

Cada vez que el ESP32 recibe una trama del simulador, calcula las potencias y publica automaticamente en los siguientes topicos:

- `analizadorRed/voltaje` (V)
- `analizadorRed/corriente` (A)
- `analizadorRed/potActiva` (W)
- `analizadorRed/potAparente` (VA)
- `analizadorRed/potReactiva` (VAR)
- `analizadorRed/energia` (kWh)

En Node-RED, configurar un nodo `mqtt in` apuntando a la IP del broker (puerto `1883`) y suscripto al topico `analizadorRed/#`.

## Estructura del proyecto

```text
.
├── platformio.ini        # Configuracion de placa, librerias y pines TFT_eSPI
├── src/
│   └── main.cpp          # Firmware del ESP32 (pantalla, recepcion USB y MQTT)
├── scada_simulador.html  # Interfaz SCADA local con conexion Web Serial
└── README.md             # Documentacion del proyecto
```
