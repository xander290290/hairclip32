/* ===== igpresentacion =====
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST   4
#define TFT_BL   32

const char* TEXTO = "@xndr_.47";
const int ANCHO_PANTALLA = 320;
const int ALTO_TEXTO = 48;
const int VELOCIDAD = 2;

Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16 lienzo(ANCHO_PANTALLA, ALTO_TEXTO);

int x = ANCHO_PANTALLA;
int anchoTexto;

void setup() {
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  tft.init(170, 320);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);

  lienzo.setTextWrap(false);
  lienzo.setTextColor(ST77XX_GREEN);
  lienzo.setTextSize(6);
  anchoTexto = strlen(TEXTO) * 6 * 6;
}

void loop() {
  lienzo.fillScreen(ST77XX_BLACK);
  lienzo.setCursor(x, 0);
  lienzo.print(TEXTO);
  tft.drawRGBBitmap(0, 61, lienzo.getBuffer(), ANCHO_PANTALLA, ALTO_TEXTO);

  x = x - VELOCIDAD;
  if (x < -anchoTexto) {
    x = ANCHO_PANTALLA;
  }
  delay(10);
}
===== fin de igpresentacion ===== */

// ===== cara con fondos: todo se controla con el boton BOOT =====
// 1 clic: sorpresa | 2 clics: guino | 3 o mas: pasa el Instagram
// Pulsacion larga: negro -> jardin -> pecera -> segundo Instagram -> negro
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <WiFi.h>
#include <WebServer.h>

#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST   4
#define TFT_BL   32
#define BOTON     0  // boton BOOT de la placa

// Red WiFi que crea la placa. Pagina de control: http://192.168.4.1
const char* WIFI_NOMBRE = "ESP32X";
const char* WIFI_CLAVE = "10221022";  // minimo 8 caracteres

const int ANCHO_PANTALLA = 320;
const int ALTO_PANTALLA = 170;

// Textos que pasan por la pantalla
const char* TEXTO_CLICS = "@xndr_.47";       // con 3 clics
const char* TEXTO_LARGA = "@miss_emma.06";   // con pulsacion larga
const int ALTO_TEXTO = 48;
const int VELOCIDAD = 2;

// Medidas de los ojos, en pixeles
const int OJO_ANCHO = 44;
const int OJO_ALTO = 64;
const int SORPRESA_ANCHO = 56;  // ojos muy abiertos
const int SORPRESA_ALTO = 80;
const int OJO_IZQ_X = 100;  // centro del ojo izquierdo
const int OJO_DER_X = 220;  // centro del ojo derecho
const int OJO_Y = 58;       // centro vertical de los dos ojos

const bool CARA_EN_PECERA = false;  // false: solo la pecera, sin cara

// Tiempos, en milisegundos
const int ESPERA_CLICS = 400;     // margen para seguir haciendo clic
const int PULSACION_LARGA = 800;  // desde aqui cuenta como larga
const int DURACION_SORPRESA = 1500;
const int DURACION_GUINO = 500;

// ----- Colores -----

constexpr uint16_t rgb(int r, int g, int b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Cada nombre es la posicion de su color en la paleta (mismo orden)
enum Color { NEGRO, BLANCO, CARA, TEXTO, AMARILLO, ROJO, ROSA, MORADO, NARANJA,
             CIELO, COLINA, HIERBA, HOJAS, TRONCO, TALLO,
             AGUA, AGUA_CLARA, ARENA, ALGA, BURBUJA };

const uint16_t PALETA[] = {
  rgb(0, 0, 0), rgb(255, 255, 255), rgb(0, 255, 255), rgb(0, 255, 0),
  rgb(255, 255, 0), rgb(255, 0, 0), rgb(255, 120, 180), rgb(170, 90, 220),
  rgb(255, 130, 0),
  rgb(135, 206, 235), rgb(110, 190, 90), rgb(60, 150, 60), rgb(30, 115, 45),
  rgb(120, 75, 40), rgb(20, 100, 30),
  rgb(20, 90, 170), rgb(50, 130, 205), rgb(225, 195, 130), rgb(30, 140, 70),
  rgb(170, 220, 255)
};

// ----- Pagina de control -----

const char PAGINA[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP32X</title>
<link rel="icon" href="data:,">
<style>
  * { box-sizing: border-box; }
  body { margin: 0 auto; padding: 20px; max-width: 420px; background: #10151c; color: #fff; font-family: sans-serif; }
  h1 { color: #0ff; text-align: center; }
  h2 { font-size: 16px; margin: 24px 0 8px; }
  .fila { display: flex; gap: 8px; }
  button, input { width: 100%; padding: 14px 8px; border: 0; border-radius: 10px; font-size: 16px; }
  button { background: #0cc; color: #012; font-weight: bold; }
  input { margin-bottom: 8px; }
  #estado { min-height: 20px; text-align: center; color: #9ab; }
</style>
</head>
<body>
  <h1>ESP32X</h1>
  <h2>Cara</h2>
  <div class="fila">
    <button onclick="enviar('sorpresa')">Sorpresa</button>
    <button onclick="enviar('guino')">Guiño</button>
  </div>
  <h2>Fondo</h2>
  <div class="fila">
    <button onclick="enviar('negro')">Negro</button>
    <button onclick="enviar('jardin')">Jardín</button>
    <button onclick="enviar('pecera')">Pecera</button>
  </div>
  <h2>Texto en la pantalla</h2>
  <input id="texto" maxlength="40" placeholder="Escribe algo...">
  <button onclick="enviarTexto()">Mostrar texto</button>
  <p id="estado"></p>
<script>
  function enviar(tipo, texto) {
    var estado = document.getElementById('estado');
    var url = '/accion?tipo=' + tipo;
    if (texto) url += '&texto=' + encodeURIComponent(texto);
    fetch(url).then(function (r) {
      estado.textContent = r.ok ? 'Enviado' : 'No se ha podido hacer';
    }).catch(function () {
      estado.textContent = 'Sin conexión con la placa';
    });
  }
  function enviarTexto() {
    // La pantalla no tiene tildes ni eñes: las cambia por la letra simple
    var t = document.getElementById('texto').value.normalize('NFD').replace(/[^ -~]/g, '').trim();
    if (t) enviar('texto', t);
  }
</script>
</body>
</html>
)rawliteral";

// ----- Estado -----

Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas8 lienzo(ANCHO_PANTALLA, ALTO_PANTALLA);  // imagen completa en memoria

enum Fondo { FONDO_NEGRO, FONDO_JARDIN, FONDO_PECERA };
int fondo = FONDO_NEGRO;

int altoIzq = OJO_ALTO;  // altura actual de cada ojo
int altoDer = OJO_ALTO;
bool sorprendida = false;

float pezX = 160, pezY = 100;       // donde esta el pez
float destinoX = 60, destinoY = 60;  // hacia donde nada
float pezVelocidad = 2;
int pezLado = -1;  // 1 mira a la derecha, -1 a la izquierda
int burbujaY = 140;

// El servidor normal espera hasta 5 s a cada conexion vacia que abre el movil,
// y mientras tanto no atiende a las demas. Este las descarta enseguida.
class ServidorRapido : public WebServer {
public:
  ServidorRapido(int puerto) : WebServer(puerto) {}

  void atender() {
    for (int i = 0; i < 4; i++) {  // varias conexiones por fotograma
      handleClient();
      if (_currentStatus == HC_NONE) continue;
      if (millis() - _statusChange < ESPERA_CONEXION) return;
      _statusChange = millis() - HTTP_MAX_DATA_WAIT - 1;  // la da por caducada
    }
  }

private:
  static const unsigned long ESPERA_CONEXION = 200;  // milisegundos
};

ServidorRapido servidor(80);
String accionWeb = "";  // lo ultimo que se ha pedido desde la pagina
String textoWeb = "";

volatile int clics = 0;
volatile unsigned long ultimoCambio = 0;

// Se ejecuta sola cada vez que el boton se pulsa o se suelta
void IRAM_ATTR alCambiar() {
  unsigned long ahora = millis();
  if (ahora - ultimoCambio > 30 && digitalRead(BOTON) == LOW) {
    clics = clics + 1;
  }
  ultimoCambio = ahora;
}

// ----- WiFi -----

void enviarPagina() {
  servidor.send_P(200, "text/html; charset=utf-8", PAGINA);
}

// Solo apunta lo que se pide; loop() lo hace cuando la cara queda libre
void recibirAccion() {
  String tipo = servidor.arg("tipo");
  bool valida = tipo == "sorpresa" || tipo == "guino" || tipo == "negro" ||
                tipo == "jardin" || tipo == "pecera" || tipo == "texto";
  if (!valida) {
    servidor.send(400, "text/plain", "Accion desconocida");
    return;
  }

  if (tipo == "texto") textoWeb = servidor.arg("texto").substring(0, 40);
  accionWeb = tipo;
  servidor.send(200, "text/plain", "OK");
}

void iniciarWifi() {
  if (WiFi.softAP(WIFI_NOMBRE, WIFI_CLAVE)) {
    Serial.print("Pagina de control: http://");
    Serial.println(WiFi.softAPIP());
  } else {
    Serial.println("No se ha podido crear la red WiFi");
  }
  servidor.on("/", enviarPagina);
  servidor.on("/accion", recibirAccion);
  servidor.enableDelay(false);  // sin pausas extra cuando no hay nadie
  servidor.begin();
}

// ----- Dibujos -----

void dibujarNube(int x, int y) {
  lienzo.fillCircle(x, y, 10, BLANCO);
  lienzo.fillCircle(x + 14, y - 5, 13, BLANCO);
  lienzo.fillCircle(x + 29, y, 10, BLANCO);
  lienzo.fillRect(x, y, 30, 11, BLANCO);
}

void dibujarFlor(int x, int y, int color) {
  lienzo.fillRect(x - 1, y, 2, 18, TALLO);
  lienzo.fillCircle(x - 4, y, 4, color);  // petalos
  lienzo.fillCircle(x + 4, y, 4, color);
  lienzo.fillCircle(x, y - 4, 4, color);
  lienzo.fillCircle(x, y + 4, 4, color);
  lienzo.fillCircle(x, y, 3, AMARILLO);  // centro
}

// Se dibuja de atras hacia delante: lo ultimo tapa a lo anterior
void dibujarJardin() {
  lienzo.fillRect(0, 0, 320, 115, CIELO);
  lienzo.fillCircle(280, 28, 17, AMARILLO);  // sol
  dibujarNube(145, 24);
  dibujarNube(262, 68);

  lienzo.fillCircle(80, 200, 115, COLINA);
  lienzo.fillCircle(250, 220, 130, COLINA);
  lienzo.fillRect(0, 115, 320, 55, HIERBA);

  // Valla
  lienzo.fillRect(0, 98, 320, 4, BLANCO);
  lienzo.fillRect(0, 110, 320, 4, BLANCO);
  for (int x = 6; x < 320; x += 20) {
    lienzo.fillRect(x, 92, 8, 30, BLANCO);
    lienzo.fillTriangle(x, 92, x + 7, 92, x + 3, 86, BLANCO);
  }

  // Arbol
  lienzo.fillRect(30, 75, 14, 58, TRONCO);
  lienzo.fillCircle(18, 62, 20, HOJAS);
  lienzo.fillCircle(54, 62, 20, HOJAS);
  lienzo.fillCircle(37, 42, 24, HOJAS);
  lienzo.fillCircle(24, 56, 4, ROJO);  // manzanas
  lienzo.fillCircle(46, 38, 4, ROJO);
  lienzo.fillCircle(57, 66, 4, ROJO);

  dibujarFlor(14, 146, ROSA);
  dibujarFlor(66, 142, ROJO);
  dibujarFlor(96, 152, BLANCO);
  dibujarFlor(128, 158, MORADO);
  dibujarFlor(194, 158, ROSA);
  dibujarFlor(228, 148, ROJO);
  dibujarFlor(262, 140, MORADO);
  dibujarFlor(298, 148, BLANCO);
}

void dibujarAlga(int x, int alto) {
  for (int y = 0; y < alto; y += 8) {
    lienzo.fillCircle(x + (y / 8 % 2) * 5, 150 - y, 5, ALGA);
  }
}

void dibujarPez(int x, int y, int lado) {
  lienzo.fillTriangle(x - lado * 14, y, x - lado * 30, y - 12, x - lado * 30, y + 12, NARANJA);  // cola
  lienzo.fillTriangle(x - 8, y - 9, x + 8, y - 9, x - lado * 6, y - 19, NARANJA);  // aleta
  lienzo.fillRoundRect(x - 20, y - 12, 40, 24, 12, NARANJA);  // cuerpo
  lienzo.fillRect(x - 3, y - 12, 6, 24, BLANCO);  // raya
  lienzo.fillCircle(x + lado * 11, y - 3, 4, BLANCO);  // ojo
  lienzo.fillCircle(x + lado * 12, y - 3, 2, NEGRO);
}

void dibujarPecera() {
  lienzo.fillRect(0, 0, 320, 170, AGUA);
  lienzo.fillRect(0, 0, 320, 12, AGUA_CLARA);  // superficie
  lienzo.fillRect(0, 150, 320, 20, ARENA);
  dibujarAlga(22, 72);
  dibujarAlga(42, 44);
  dibujarAlga(278, 52);
  dibujarAlga(298, 84);

  lienzo.drawCircle(62, burbujaY, 4, BURBUJA);
  lienzo.drawCircle(70, burbujaY + 22, 3, BURBUJA);
  lienzo.drawCircle(260, burbujaY + 10, 5, BURBUJA);

  dibujarPez(int(pezX), int(pezY), pezLado);
}

// Un ojo con borde negro, para que se vea sobre cualquier fondo
void dibujarOjo(int x, int ancho, int alto, int radio) {
  int r = min(alto / 2, radio);
  lienzo.fillRoundRect(x - ancho / 2 - 3, OJO_Y - alto / 2 - 3, ancho + 6, alto + 6, r + 3, NEGRO);
  lienzo.fillRoundRect(x - ancho / 2, OJO_Y - alto / 2, ancho, alto, r, CARA);
}

// Una curva hecha con circulos pequenos
void dibujarCurva(int grosor, int color) {
  for (int dx = -45; dx <= 45; dx += 1) {
    lienzo.fillCircle(160 + dx, 142 - dx * dx / 80, grosor, color);
  }
}

void dibujarCara() {
  if (sorprendida) {
    dibujarOjo(OJO_IZQ_X, SORPRESA_ANCHO, SORPRESA_ALTO, 28);
    dibujarOjo(OJO_DER_X, SORPRESA_ANCHO, SORPRESA_ALTO, 28);
    lienzo.fillCircle(160, 136, 25, NEGRO);  // boca en forma de O
    lienzo.fillCircle(160, 136, 22, CARA);
    lienzo.fillCircle(160, 136, 14, NEGRO);
  } else {
    dibujarOjo(OJO_IZQ_X, OJO_ANCHO, altoIzq, 18);
    dibujarOjo(OJO_DER_X, OJO_ANCHO, altoDer, 18);
    dibujarCurva(7, NEGRO);
    dibujarCurva(4, CARA);
  }
}

// ----- Movimiento -----

// Nada hacia su destino y, al llegar, elige otro al azar
void moverPez() {
  float dx = destinoX - pezX;
  float dy = destinoY - pezY;
  float distancia = sqrtf(dx * dx + dy * dy);

  if (distancia <= pezVelocidad) {
    destinoX = random(35, 286);
    destinoY = random(35, 135);
    pezVelocidad = random(10, 40) / 10.0;  // de 1 a 3,9 pixeles
    return;
  }

  pezX += dx / distancia * pezVelocidad;
  pezY += dy / distancia * pezVelocidad;
  if (dx > 1) pezLado = 1;
  else if (dx < -1) pezLado = -1;
}

// Envia a la pantalla las filas indicadas del lienzo
void enviarLienzo(int desdeY, int alto) {
  static uint16_t fila[ANCHO_PANTALLA];
  uint8_t* pixeles = lienzo.getBuffer() + desdeY * ANCHO_PANTALLA;

  tft.startWrite();
  tft.setAddrWindow(0, desdeY, ANCHO_PANTALLA, alto);
  for (int y = 0; y < alto; y++) {
    for (int x = 0; x < ANCHO_PANTALLA; x++) {
      fila[x] = PALETA[*pixeles++];
    }
    tft.writePixels(fila, ANCHO_PANTALLA);
  }
  tft.endWrite();
}

// Monta un fotograma completo (fondo y cara) y lo muestra
void dibujarEscena() {
  if (fondo == FONDO_JARDIN) {
    dibujarJardin();
  } else if (fondo == FONDO_PECERA) {
    moverPez();
    burbujaY -= 2;
    if (burbujaY < 12) burbujaY = 145;
    dibujarPecera();
  } else {
    lienzo.fillScreen(NEGRO);
  }

  if (fondo != FONDO_PECERA || CARA_EN_PECERA) dibujarCara();
  enviarLienzo(0, ALTO_PANTALLA);
  servidor.atender();  // atiende a la pagina web
  delay(1);
}

// Como delay(), pero sin que el pez se pare
void esperar(unsigned long ms) {
  unsigned long inicio = millis();
  while (millis() - inicio < ms) {
    dibujarEscena();
  }
}

// ----- Animaciones -----

// Cierra y abre el ojo derecho, y tambien el izquierdo si los dos es true
void cerrarYAbrir(bool losDos, int pausa) {
  for (int alto = OJO_ALTO - 14; alto >= 6; alto -= 14) {  // cerrar
    altoDer = alto;
    if (losDos) altoIzq = alto;
    dibujarEscena();
  }
  esperar(pausa);
  for (int alto = 22; alto <= OJO_ALTO; alto += 14) {  // abrir
    altoDer = alto;
    if (losDos) altoIzq = alto;
    dibujarEscena();
  }
  altoIzq = OJO_ALTO;
  altoDer = OJO_ALTO;
}

void parpadear() {
  cerrarYAbrir(true, 60);
}

void guinar() {
  cerrarYAbrir(false, DURACION_GUINO);
}

void sorprender() {
  sorprendida = true;
  esperar(DURACION_SORPRESA);
  sorprendida = false;
}

// El texto cruza la pantalla una vez
void pasarTexto(const char* texto) {
  int anchoTexto = strlen(texto) * 6 * 6;
  int arriba = (ALTO_PANTALLA - ALTO_TEXTO) / 2;
  lienzo.fillScreen(NEGRO);
  enviarLienzo(0, ALTO_PANTALLA);

  for (int x = ANCHO_PANTALLA; x >= -anchoTexto; x -= VELOCIDAD) {
    lienzo.fillScreen(NEGRO);
    lienzo.setCursor(x, arriba);
    lienzo.print(texto);
    enviarLienzo(arriba, ALTO_TEXTO);
    servidor.atender();
    delay(8);
  }
}

// Pulsacion larga: pasa al siguiente fondo
void siguienteFondo() {
  if (fondo == FONDO_NEGRO) {
    fondo = FONDO_JARDIN;
  } else if (fondo == FONDO_JARDIN) {
    fondo = FONDO_PECERA;
  } else {
    pasarTexto(TEXTO_LARGA);
    fondo = FONDO_NEGRO;
  }

  while (digitalRead(BOTON) == LOW) {  // espera a que sueltes el boton
    dibujarEscena();
  }
  esperar(50);  // ignora los rebotes al soltarlo
}

// Hace lo que se ha pedido desde la pagina
void hacerAccionWeb() {
  String accion = accionWeb;
  String texto = textoWeb;  // copia, por si llega otro texto mientras pasa este
  accionWeb = "";

  if (accion == "sorpresa") sorprender();
  else if (accion == "guino") guinar();
  else if (accion == "negro") fondo = FONDO_NEGRO;
  else if (accion == "jardin") fondo = FONDO_JARDIN;
  else if (accion == "pecera") fondo = FONDO_PECERA;
  else if (accion == "texto") pasarTexto(texto.c_str());
}

// ----- Programa principal -----

void setup() {
  Serial.begin(115200);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  pinMode(BOTON, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BOTON), alCambiar, CHANGE);

  tft.init(170, 320);
  tft.setRotation(1);

  lienzo.setTextWrap(false);
  lienzo.setTextColor(TEXTO);
  lienzo.setTextSize(6);

  iniciarWifi();
}

void loop() {
  static unsigned long ultimoParpadeo = 0;
  static unsigned long espera = 2000;

  unsigned long cambio = ultimoCambio;
  unsigned long tiempo = millis() - cambio;  // desde que se pulso o se solto
  bool pulsado = digitalRead(BOTON) == LOW;

  if (clics > 0 && pulsado && tiempo >= PULSACION_LARGA) {
    siguienteFondo();
    clics = 0;
    ultimoParpadeo = millis();
  } else if (clics > 0 && !pulsado && tiempo > ESPERA_CLICS) {
    int total = clics;

    if (total == 1) sorprender();
    else if (total == 2) guinar();
    else pasarTexto(TEXTO_CLICS);

    clics = 0;  // olvida los clics hechos durante la animacion
    ultimoParpadeo = millis();
  }

  if (accionWeb != "") {
    hacerAccionWeb();
    ultimoParpadeo = millis();
  }

  // No parpadea mientras se estan contando clics
  if (clics == 0 && millis() - ultimoParpadeo >= espera) {
    parpadear();
    ultimoParpadeo = millis();
    espera = random(1500, 4000);
  }

  dibujarEscena();
}
