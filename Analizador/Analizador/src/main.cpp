#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <TFT_eSPI.h>

TFT_eSPI tft = TFT_eSPI();

// ==========================================
// 0. WIFI Y MQTT
// ==========================================
const char* ssid = "Estudiantes";
const char* password = "educar_2018";

const char* mqtt_server = "10.0.0.74";
const int mqtt_port = 1883;
const char* client_id = "ESP32_AnalizadorRed";

WiFiClient espClient;
PubSubClient client(espClient);

// ==========================================
// 1. CONFIGURACIÓN DE PINES Y HARDWARE
// ==========================================
#define PIN_ACS712     34
#define PIN_VOLTAGE    36   // OJO: tu codigo original tenia 35; tu tabla de pines dice GPIO36. Verificar cableado real.
#define PIN_BTN_SIG    32  
#define PIN_BTN_ANT    33  

// --- CALIBRACIÓN DE SENSORES ---
// Ajusta este valor según las resistencias de tu divisor de voltaje
const float CALIBRACION_VOLTAJE = 0.85; 
// Ajusta este valor según tu modelo de ACS712 (Ej: 0.075 para el de 30A)
const float CALIBRACION_CORRIENTE = 0.075; 

// ==========================================
// 2. DISEÑO Y COLORES (RGB565)
// ==========================================
#define COLOR_FONDO       0xF79E
#define COLOR_TARJETA     0xFFFF
#define COLOR_PRIMARIO    0x2C38 
#define COLOR_SECUNDARIO  0x05BB 
#define COLOR_ACCENT      0x869F 
#define COLOR_TEXTO_CLA   0x5B2E
#define COLOR_PISTA_BARRA 0xE71C
// --- Colores extra de la interfaz ---
#define COLOR_SOMBRA      0xD6DB   // Sombra suave de las tarjetas
#define COLOR_PUNTO_OFF   0xBDF7   // Puntos de paginación inactivos
#define COLOR_OK          0x2E6E   // Verde (conectado)
#define COLOR_ERROR       0xE267   // Rojo (desconectado)
#define COLOR_AVISO       0xF4E2   // Naranja (conectando)

// ==========================================
// 3. VARIABLES GLOBALES
// ==========================================
struct Mediciones {
  float tension;
  float corriente;
  float potActiva;
  float potAparente;
  float potReactiva;
  int potActivaPct;
  int potAparentePct;
  int potReactivaPct;
  float energiaAcumulada;
};
Mediciones red = {0.0, 0.0, 0.0, 0.0, 0.0, 0, 0, 0, 0.0};

unsigned long ultimoCalculoEnergia = 0;
int pantallaActual = 0;
const int TOTAL_PANTALLAS = 3;
bool requiereRedibujar = true; 
bool enArranque = true;   // Solo para saber dónde dibujar los mensajes de conexión

// Declaración de funciones
void procesarBotones();
void dibujarEstructuraPantalla(int pagina);
void actualizarDatosPantalla(int pagina);
void dibujarPaginacion(int pagina);
void dibujarBarra(int x, int y, int anchoTotal, int alto, int porcentaje, uint16_t colorRelleno);
float leerTensionRMS();
float leerCorrienteRMS();
void conectarWiFi();
void reconectarMQTT();
void publicarMQTT();

// Funciones auxiliares de interfaz (solo dibujo)
void dibujarPantallaArranque();
void dibujarEstadoArranque(int linea, const String& texto, uint16_t colorPunto);
void dibujarEncabezado(const char* titulo, int pagina);
void dibujarEstadoConexion();
void dibujarTarjeta(int x, int y, int w, int h, uint16_t color);
void iconoRayo(int cx, int cy, uint16_t color, int escala = 1);
void iconoOnda(int x, int yc, int ancho, int amp, int ciclos, uint16_t color);

// ==========================================
// 4. SETUP (Inicialización)
// ==========================================
void setup() {
  Serial.begin(115200);

  pinMode(PIN_ACS712, INPUT);
  pinMode(PIN_VOLTAGE, INPUT);
  pinMode(PIN_BTN_SIG, INPUT_PULLUP);
  pinMode(PIN_BTN_ANT, INPUT_PULLUP);

  tft.init();
  tft.setRotation(0); 

  // Pantalla de arranque mientras conecta WiFi/MQTT
  dibujarPantallaArranque();
  conectarWiFi();
  client.setServer(mqtt_server, mqtt_port);
  reconectarMQTT();
  enArranque = false;

  ultimoCalculoEnergia = millis();

  // debug temporal
  Serial.print("Raw ADC pin 36: ");
  Serial.println(analogRead(36));
  Serial.print("Raw ADC pin 35: ");
  Serial.println(analogRead(35));
  delay(300);
}

// ==========================================
// 5. LOOP (Bucle Principal)
// ==========================================
void loop() {
  static unsigned long ultimoRefresco = 0;

  // Mantener conexión MQTT viva
  if (!client.connected()) {
    reconectarMQTT();
  }
  client.loop();

  // Escuchar botones constantemente
  procesarBotones();

  // Cambiar estructura si se movió de página
  if (requiereRedibujar) {
    tft.fillScreen(COLOR_FONDO);
    dibujarEstructuraPantalla(pantallaActual);
    dibujarPaginacion(pantallaActual);
    actualizarDatosPantalla(pantallaActual); // Muestra los últimos valores al instante
    requiereRedibujar = false;
  }

  // Leer sensores y refrescar números cada 500ms
  if (millis() - ultimoRefresco > 500) {
    unsigned long tiempoTranscurrido = millis() - ultimoCalculoEnergia;
    ultimoCalculoEnergia = millis();
    ultimoRefresco = millis();

    // Lectura de Sensores
    red.tension = leerTensionRMS();
    red.corriente = leerCorrienteRMS();

    // Filtro para limpiar ruido si no hay nada conectado
    if (red.corriente < 0.15) red.corriente = 0.0;
    if (red.tension < 30.0) red.tension = 0.0;

    // Cálculos Eléctricos
    red.potAparente = red.tension * red.corriente; 
    red.potActiva = red.potAparente * 0.95; // PF 0.95 simulado
    
    float diffP = (red.potAparente * red.potAparente) - (red.potActiva * red.potActiva);
    red.potReactiva = (diffP > 0) ? sqrt(diffP) : 0.0; 

    // Porcentajes para las barras (Escala 2500W máx)
    float potenciaMax = 2500.0; 
    red.potActivaPct = constrain((red.potActiva / potenciaMax) * 100, 0, 100);
    red.potAparentePct = constrain((red.potAparente / potenciaMax) * 100, 0, 100);
    red.potReactivaPct = constrain((red.potReactiva / potenciaMax) * 100, 0, 100);

    // Integración de Energía
    float horas = tiempoTranscurrido / 3600000.0;
    red.energiaAcumulada += (red.potActiva * horas) / 1000.0;

    // Enviar los números actualizados a la pantalla
    actualizarDatosPantalla(pantallaActual);

    // Publicar por MQTT
    publicarMQTT();
  }
}

// ==========================================
// 6. FUNCIONES DE RED (WIFI Y MQTT)
// ==========================================
void conectarWiFi() {
  dibujarEstadoArranque(0, "Conectando WiFi...", COLOR_AVISO);

  WiFi.begin(ssid, password);
  int parpadeo = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    // Punto parpadeante mientras espera
    tft.fillCircle(30, 222, 4, (parpadeo++ % 2) ? COLOR_AVISO : COLOR_PRIMARIO);
  }
  Serial.println("\nWiFi conectado");
  Serial.println(WiFi.localIP());
  dibujarEstadoArranque(0, "WiFi OK  " + WiFi.localIP().toString(), COLOR_OK);
}

void reconectarMQTT() {
  if (enArranque) {
    dibujarEstadoArranque(1, "Conectando MQTT...", COLOR_AVISO);
  } else {
    // Aviso en el encabezado sin tapar las tarjetas
    tft.fillRect(0, 0, 240, 36, COLOR_ERROR);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(COLOR_TARJETA);
    tft.drawString("Reconectando MQTT...", 120, 18, 2);
    tft.setTextDatum(TL_DATUM);
  }

  while (!client.connected()) {
    Serial.println("Conectando a MQTT...");
    if (client.connect(client_id)) {
      Serial.println("Conectado al broker MQTT");
      if (enArranque) dibujarEstadoArranque(1, "MQTT OK  " + String(mqtt_server), COLOR_OK);
    } else {
      Serial.print("Fallo, rc=");
      Serial.print(client.state());
      Serial.println(" reintentando en 2s");
      if (enArranque) dibujarEstadoArranque(1, "MQTT rc=" + String(client.state()) + "  reintentando", COLOR_ERROR);
      delay(2000);
    }
  }

  if (!enArranque) requiereRedibujar = true; // Restaurar la pantalla tras el aviso
}

void publicarMQTT() {
  client.publish("analizadorRed/voltaje", String(red.tension, 1).c_str());
  client.publish("analizadorRed/corriente", String(red.corriente, 2).c_str());
  client.publish("analizadorRed/potActiva", String(red.potActiva, 1).c_str());
  client.publish("analizadorRed/potAparente", String(red.potAparente, 1).c_str());
  client.publish("analizadorRed/potReactiva", String(red.potReactiva, 1).c_str());
  client.publish("analizadorRed/energia", String(red.energiaAcumulada, 3).c_str());
}

// ==========================================
// 7. FUNCIONES DE HARDWARE Y SENSORES
// ==========================================
void procesarBotones() {
  static unsigned long ultimoClick = 0;
  if (millis() - ultimoClick > 300) { // Antirrebote
    if (digitalRead(PIN_BTN_SIG) == LOW) {
      pantallaActual = (pantallaActual + 1) % TOTAL_PANTALLAS;
      requiereRedibujar = true;
      ultimoClick = millis();
    }
    if (digitalRead(PIN_BTN_ANT) == LOW) {
      pantallaActual--;
      if (pantallaActual < 0) pantallaActual = TOTAL_PANTALLAS - 1;
      requiereRedibujar = true;
      ultimoClick = millis();
    }
  }
}

float leerTensionRMS() {
  long sumaCuadrados = 0; int Muestras = 0; 
  unsigned long inicio = millis();
  
  while (millis() - inicio < 40) { // Muestrear 2 ciclos (40ms)
    long raw = analogRead(PIN_VOLTAGE);
    long centrado = raw - 2070; // Centrar el ADC
    sumaCuadrados += centrado * centrado; 
    Muestras++;
  }
  return sqrt((float)sumaCuadrados / Muestras) * CALIBRACION_VOLTAJE;
}

float leerCorrienteRMS() {
  long sumaCuadrados = 0; int Muestras = 0; 
  unsigned long inicio = millis();
  
  while (millis() - inicio < 40) { 
    long raw = analogRead(PIN_ACS712);
    long centrado = raw - 2070; 
    sumaCuadrados += centrado * centrado; 
    Muestras++;
  }
  return sqrt((float)sumaCuadrados / Muestras) * CALIBRACION_CORRIENTE;
}

// ==========================================
// 8. FUNCIONES DE DIBUJO E INTERFAZ
// ==========================================

// ---------- Elementos reutilizables ----------
void dibujarPantallaArranque() {
  tft.fillScreen(COLOR_PRIMARIO);

  // Logo: anillo con rayo
  tft.fillCircle(120, 88, 36, COLOR_SECUNDARIO);
  tft.fillCircle(120, 88, 30, COLOR_PRIMARIO);
  iconoRayo(120, 88, COLOR_TARJETA, 2);

  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(COLOR_TARJETA);
  tft.drawString("ANALIZADOR", 120, 140, 4);
  tft.setTextColor(COLOR_ACCENT);
  tft.drawString("DE RED ELECTRICA", 120, 170, 2);
  tft.setTextDatum(TL_DATUM);

  tft.fillRoundRect(70, 198, 100, 3, 1, COLOR_SECUNDARIO);
}

void dibujarEstadoArranque(int linea, const String& texto, uint16_t colorPunto) {
  int y = 214 + linea * 26;
  tft.fillRect(18, y - 2, 210, 22, COLOR_PRIMARIO);
  tft.fillCircle(30, y + 8, 4, colorPunto);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(COLOR_TARJETA, COLOR_PRIMARIO);
  tft.drawString(texto, 42, y + 8, 2);
  tft.setTextDatum(TL_DATUM);
}

void dibujarEncabezado(const char* titulo, int pagina) {
  tft.fillRect(0, 0, 240, 36, COLOR_PRIMARIO);
  tft.fillRect(0, 36, 240, 3, COLOR_SECUNDARIO);

  // Título centrado
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(COLOR_TARJETA);
  tft.drawString(titulo, 120, 18, 2);

  // Número de página a la izquierda
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(COLOR_ACCENT);
  tft.drawString(String(pagina + 1) + "/" + String(TOTAL_PANTALLAS), 10, 18, 2);
  tft.setTextDatum(TL_DATUM);

  dibujarEstadoConexion();
}

// Dos puntos en el encabezado: WiFi (izq) y MQTT (der)
void dibujarEstadoConexion() {
  bool wifiOk = (WiFi.status() == WL_CONNECTED);
  bool mqttOk = client.connected();
  tft.fillCircle(212, 18, 4, wifiOk ? COLOR_OK : COLOR_ERROR);
  tft.fillCircle(227, 18, 4, mqttOk ? COLOR_OK : COLOR_ERROR);
}

void dibujarTarjeta(int x, int y, int w, int h, uint16_t color) {
  tft.fillRoundRect(x + 2, y + 3, w, h, 10, COLOR_SOMBRA); // sombra
  tft.fillRoundRect(x, y, w, h, 10, color);
}

void iconoRayo(int cx, int cy, uint16_t color, int s) {
  tft.fillTriangle(cx + 3 * s, cy - 9 * s, cx - 5 * s, cy + 2 * s, cx + 1 * s, cy + 2 * s, color);
  tft.fillTriangle(cx - 1 * s, cy - 2 * s, cx + 5 * s, cy - 2 * s, cx - 3 * s, cy + 9 * s, color);
}

void iconoOnda(int x, int yc, int ancho, int amp, int ciclos, uint16_t color) {
  int yPrev = yc;
  for (int i = 0; i <= ancho; i++) {
    int yv = yc - (int)(amp * sin(i * 2.0 * PI * ciclos / ancho));
    if (i > 0) {
      tft.drawLine(x + i - 1, yPrev, x + i, yv, color);
      tft.drawLine(x + i - 1, yPrev + 1, x + i, yv + 1, color); // trazo de 2px
    }
    yPrev = yv;
  }
}

// ---------- Datos de la página de potencia ----------
const char* NOMBRES_POT[3]  = {"ACTIVA", "APARENTE", "REACTIVA"};
const char* UNIDADES_POT[3] = {"W", "VA", "VAR"};
const uint16_t COLORES_POT[3] = {COLOR_PRIMARIO, COLOR_SECUNDARIO, COLOR_ACCENT};
const int Y_POT[3] = {48, 122, 196};

// ---------- Estructura estática de cada pantalla ----------
void dibujarEstructuraPantalla(int pagina) {
  tft.setTextDatum(TL_DATUM);

  if (pagina == 0) {
    dibujarEncabezado("VOLTAJE Y CORRIENTE", pagina);

    // --- Tarjeta TENSIÓN ---
    dibujarTarjeta(10, 48, 220, 106, COLOR_TARJETA);
    tft.fillRoundRect(10, 60, 5, 82, 2, COLOR_PRIMARIO);
    tft.fillCircle(36, 74, 14, COLOR_FONDO);
    iconoRayo(36, 74, COLOR_PRIMARIO);
    tft.setTextColor(COLOR_TEXTO_CLA);
    tft.drawString("TENSION", 58, 60, 2);
    tft.setTextColor(COLOR_ACCENT);
    tft.drawString("Valor eficaz (RMS)", 58, 78, 1);
    tft.setTextColor(COLOR_SECUNDARIO);
    tft.drawString("V", 198, 116, 4);

    // --- Tarjeta CORRIENTE ---
    dibujarTarjeta(10, 166, 220, 106, COLOR_TARJETA);
    tft.fillRoundRect(10, 178, 5, 82, 2, COLOR_SECUNDARIO);
    tft.fillCircle(36, 192, 14, COLOR_FONDO);
    iconoOnda(28, 192, 16, 5, 1, COLOR_SECUNDARIO);
    tft.setTextColor(COLOR_TEXTO_CLA);
    tft.drawString("CORRIENTE", 58, 178, 2);
    tft.setTextColor(COLOR_ACCENT);
    tft.drawString("Valor eficaz (RMS)", 58, 196, 1);
    tft.setTextColor(COLOR_SECUNDARIO);
    tft.drawString("A", 198, 234, 4);

  } else if (pagina == 1) {
    dibujarEncabezado("MONITOR DE POTENCIA", pagina);

    for (int i = 0; i < 3; i++) {
      int y = Y_POT[i];
      dibujarTarjeta(10, y, 220, 64, COLOR_TARJETA);
      tft.fillCircle(25, y + 16, 5, COLORES_POT[i]);
      tft.setTextColor(COLOR_TEXTO_CLA);
      tft.drawString(NOMBRES_POT[i], 37, y + 9, 2);
      tft.drawString(UNIDADES_POT[i], 193, y + 16, 2);
    }

  } else if (pagina == 2) {
    dibujarEncabezado("ENERGIA TOTAL", pagina);

    // --- Tarjeta principal de energía ---
    dibujarTarjeta(10, 48, 220, 124, COLOR_PRIMARIO);
    tft.fillCircle(34, 72, 14, COLOR_SECUNDARIO);
    iconoRayo(34, 72, COLOR_TARJETA);
    tft.setTextColor(COLOR_TARJETA);
    tft.drawString("ENERGIA ACUMULADA", 56, 64, 2);
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(COLOR_ACCENT);
    tft.drawString("kWh", 120, 150, 2);
    tft.setTextDatum(TL_DATUM);

    // --- Tarjeta frecuencia ---
    dibujarTarjeta(10, 184, 106, 84, COLOR_TARJETA);
    tft.setTextColor(COLOR_TEXTO_CLA);
    tft.drawString("FRECUENCIA", 22, 194, 2);
    tft.setTextColor(COLOR_PRIMARIO);
    tft.drawString("50.0", 22, 214, 4);
    tft.setTextColor(COLOR_TEXTO_CLA);
    tft.drawString("Hz", 26 + tft.textWidth("50.0", 4), 222, 2);
    iconoOnda(22, 254, 82, 5, 2, COLOR_SECUNDARIO);

    // --- Tarjeta factor de potencia ---
    dibujarTarjeta(124, 184, 106, 84, COLOR_TARJETA);
    tft.setTextColor(COLOR_TEXTO_CLA);
    tft.drawString("FACTOR P.", 136, 194, 2);
    tft.setTextColor(COLOR_PRIMARIO);
    tft.drawString("0.95", 136, 214, 4);
    tft.setTextColor(COLOR_TEXTO_CLA);
    tft.drawString("cos", 140 + tft.textWidth("0.95", 4), 222, 2);
    dibujarBarra(136, 251, 82, 6, 95, COLOR_SECUNDARIO);
  }
}

// ---------- Valores que cambian (sin parpadeo gracias al padding) ----------
void actualizarDatosPantalla(int pagina) {
  if (pagina == 0) {
    tft.setTextDatum(TR_DATUM);
    tft.setTextColor(COLOR_PRIMARIO, COLOR_TARJETA);
    tft.setTextPadding(150);
    tft.drawFloat(red.tension, 1, 192, 96, 6);
    tft.drawFloat(red.corriente, 2, 192, 214, 6);

  } else if (pagina == 1) {
    float valores[3] = {red.potActiva, red.potAparente, red.potReactiva};
    int pcts[3] = {red.potActivaPct, red.potAparentePct, red.potReactivaPct};

    for (int i = 0; i < 3; i++) {
      int y = Y_POT[i];
      // Valor principal
      tft.setTextDatum(TR_DATUM);
      tft.setTextColor(COLORES_POT[i], COLOR_TARJETA);
      tft.setTextPadding(88);
      tft.drawFloat(valores[i], 1, 188, y + 8, 4);
      // Barra + porcentaje
      dibujarBarra(20, y + 44, 160, 8, pcts[i], COLORES_POT[i]);
      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(COLOR_TEXTO_CLA, COLOR_TARJETA);
      tft.setTextPadding(36);
      tft.drawString(String(pcts[i]) + "%", 222, y + 48, 2);
    }

  } else if (pagina == 2) {
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(COLOR_TARJETA, COLOR_PRIMARIO);
    tft.setTextPadding(200);
    tft.drawFloat(red.energiaAcumulada, 3, 120, 96, 6);
  }

  tft.setTextPadding(0);
  tft.setTextDatum(TL_DATUM);
  dibujarEstadoConexion();
}

void dibujarPaginacion(int pagina) {
  int xCentro = 120;
  tft.fillRect(0, 286, 240, 20, COLOR_FONDO);
  for (int i = 0; i < TOTAL_PANTALLAS; i++) {
    int x = xCentro + ((i - 1) * 22);
    if (i == pagina) {
      tft.fillRoundRect(x - 10, 293, 20, 7, 3, COLOR_PRIMARIO); // píldora activa
    } else {
      tft.fillCircle(x, 296, 3, COLOR_PUNTO_OFF);
    }
  }
}

void dibujarBarra(int x, int y, int anchoTotal, int alto, int porcentaje, uint16_t colorRelleno) {
  int r = alto / 2;
  int anchoRelleno = map(porcentaje, 0, 100, 0, anchoTotal);

  // Pista (parte vacía) con extremos redondeados
  if (anchoRelleno < 2 * r) tft.fillRoundRect(x, y, 2 * r, alto, r, COLOR_PISTA_BARRA);
  if (anchoRelleno < anchoTotal) {
    int inicio = x + anchoRelleno;
    int finRecto = x + anchoTotal - r;
    if (finRecto > inicio) tft.fillRect(inicio, y, finRecto - inicio, alto, COLOR_PISTA_BARRA);
    if (anchoRelleno <= anchoTotal - 2 * r) tft.fillRoundRect(x + anchoTotal - 2 * r, y, 2 * r, alto, r, COLOR_PISTA_BARRA);
  }

   // Relleno
  if (anchoRelleno >= alto) tft.fillRoundRect(x, y, anchoRelleno, alto, r, colorRelleno);
  else if (anchoRelleno > 0) tft.fillRect(x, y, anchoRelleno, alto, colorRelleno);
}