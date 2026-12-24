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

// ===== Control con el boton BOOT o desde el movil (http://192.168.4.1) =====
// 1 clic: guino | 2 clics: mira a los lados | 3 clics: pasa @xndr_.47
// Pulsacion larga: cara -> pecera -> @miss_emma.06 en bucle -> fantasma -> cara
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>

#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST   4
#define TFT_BL   32
#define BOTON     0  // boton BOOT de la placa

// Red WiFi que crea la placa
const char* WIFI_NOMBRE = "ESP32X";
const char* WIFI_CLAVE = "10221022";  // minimo 8 caracteres

const int ANCHO_PANTALLA = 320;
const int ALTO_PANTALLA = 170;

// Textos del boton
const char* IG_CLICS = "@xndr_.47";      // 3 clics, una vez
const char* IG_LARGA = "@miss_emma.06";  // pulsacion larga, en bucle
const int IG_TAMANO = 6;
const int VELOCIDAD_TEXTO = 110;  // pixeles por segundo

// Medidas de la cara, en pixeles
const int OJO_ANCHO = 44;
const int OJO_ALTO = 64;
const int OJO_IZQ_X = 100;  // centro del ojo izquierdo
const int OJO_DER_X = 220;  // centro del ojo derecho
const int OJO_Y = 58;       // centro vertical de los dos ojos
const int MIRADA = 30;      // cuanto se mueven los ojos al mirar a un lado

// Tiempos, en milisegundos
const int ESPERA_CLICS = 400;     // margen para seguir haciendo clic
const int PULSACION_LARGA = 800;  // desde aqui cuenta como larga
const int DURACION_GUINO = 500;
const int DURACION_MIRADA = 400;  // cuanto se queda mirando a cada lado

// ----- Colores -----

constexpr uint16_t rgb(int r, int g, int b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

const uint16_t AZUL_TEXTO = rgb(30, 120, 255);

// Cada nombre es la posicion de su color en la paleta (mismo orden)
enum Color { NEGRO, BLANCO, CARA, TEXTO, NARANJA, AZUL,
             AGUA, AGUA_CLARA, ARENA, ALGA, BURBUJA,
             MENTA, VERDE_AZULADO, CORAL, CORAL_OSCURO, ROSA, BOTA };

uint16_t paleta[] = {
  rgb(0, 0, 0), rgb(255, 255, 255), rgb(0, 255, 255), rgb(30, 120, 255),
  rgb(255, 130, 0), rgb(60, 170, 255),
  rgb(10, 55, 115), rgb(40, 110, 180), rgb(225, 195, 130), rgb(30, 140, 70),
  rgb(170, 220, 255),
  rgb(190, 245, 220), rgb(60, 150, 140), rgb(255, 110, 90), rgb(190, 60, 60),
  rgb(255, 160, 180), rgb(150, 95, 55)
};

// ----- Fantasma en pixel art: cada letra es un cuadrado de color -----

const int PIXEL = 5;  // tamano de cada cuadrado

const char* const FANTASMA_CUERPO[17] = {
  ".........TT.........",
  ".......TTMMT........",
  ".......TMTTT........",
  ".....TTTMMTTT.......",
  "....TMMMMMMMMTT.....",
  "...TMWWMMMMMMMMT....",
  "..TMWWMMMMMMMMMMT...",
  "..TMWMMMMMNMMMNMT...",
  "..TMMMMMMMNMMMNMT...",
  "..TMMMMMMMNMMMNMT...",
  "..TMMMMMMPMMMMMPT...",
  "..TMMMMMMMMNNMMMT...",
  "..TOOOOOOOOOOOOOT...",
  ".TOODOOOOOOOODOOT...",
  "TOODTMMMMMMMMMMT....",
  ".OO.TMMMMMMMMMT.....",
  ".....TTTTTTTTT......"
};

const char* const FANTASMA_PIERNAS[2][3] = {
  { ".....TT.....TT......",
    "....BBB......BBB....",
    "...BBBB......BBBB..." },
  { ".......TT.TT........",
    ".......BBBBBB.......",
    ".......BBBBBBB......" }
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
  [hidden] { display: none !important; }
  body { margin: 0 auto; padding: 16px 16px 64px; max-width: 440px; background: #10151c; color: #fff; font-family: sans-serif; }
  h1 { color: #0ff; text-align: center; margin: 8px 0; }
  h2 { font-size: 17px; margin: 28px 0 10px; }
  .botones { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; }
  button, input, select { width: 100%; min-height: 48px; padding: 10px; border: 0; border-radius: 10px; font-size: 16px; }
  button { background: #0cc; color: #012; font-weight: bold; }
  label { display: block; margin: 12px 0; font-size: 15px; }
  label input, label select { margin-top: 6px; }
  input[type=range] { padding: 0; }
  input[type=color] { padding: 4px; background: #fff; }
  input[type=file] { background: #1d2630; color: #fff; }
  canvas { display: block; width: 100%; margin: 12px 0; border-radius: 10px; background: #000; }
  #estado { position: fixed; left: 0; right: 0; bottom: 0; margin: 0; padding: 14px; text-align: center; background: #1d2630; }
</style>
</head>
<body>
  <h1>ESP32X</h1>

  <h2>Gestos</h2>
  <div class="botones">
    <button onclick="accion('guino')">Guiño</button>
    <button onclick="accion('mirar')">Mirar a los lados</button>
    <button onclick="accion('ig')">@xndr_.47 una vez</button>
  </div>

  <h2>Pantallas</h2>
  <div class="botones">
    <button onclick="accion('cara')">Cara</button>
    <button onclick="accion('pecera')">Pecera</button>
    <button onclick="accion('igloop')">@miss_emma.06</button>
    <button onclick="accion('fantasma')">Fantasma</button>
  </div>

  <h2>Texto</h2>
  <input id="texto" maxlength="50" placeholder="Escribe algo..." aria-label="Texto">
  <label>Color <input id="color" type="color" value="#1e78ff"></label>
  <label>Tamaño: <span id="verTamano">6</span>
    <input id="tamano" type="range" min="1" max="20" value="6"></label>
  <label>Movimiento
    <select id="mueve">
      <option value="1">De derecha a izquierda</option>
      <option value="0">Fijo en el centro</option>
    </select></label>
  <label>Duración
    <select id="duracion">
      <option value="vez">Una pasada</option>
      <option value="segundos">Unos segundos</option>
      <option value="bucle">En bucle</option>
    </select></label>
  <label id="cajaSegundos">Segundos
    <input id="segundos" type="number" min="1" max="3600" value="10"></label>
  <button onclick="enviarTexto()">Mostrar texto</button>

  <h2>Imagen</h2>
  <input id="archivo" type="file" accept="image/*" aria-label="Elegir imagen">
  <label>Ajuste
    <select id="ajuste">
      <option value="entera">Ver la imagen entera</option>
      <option value="llenar">Llenar la pantalla (recorta)</option>
    </select></label>
  <canvas id="vista" width="320" height="170"></canvas>
  <div class="botones">
    <button onclick="enviarImagen()">Subir y mostrar</button>
    <button onclick="accion('imagen')">Mostrar la guardada</button>
  </div>

  <p id="estado">Listo</p>
<script>
  function el(id) { return document.getElementById(id); }
  function decir(t) { el('estado').textContent = t; }
  function pedir(url, opciones) {
    decir('Enviando...');
    return fetch(url, opciones)
      .then(function (r) { return r.text(); })
      .then(decir)
      .catch(function () { decir('Sin conexión con la placa'); });
  }
  function accion(tipo) { return pedir('/accion?tipo=' + tipo); }

  // ----- Texto -----
  function revisarOpciones() {
    var fijo = el('mueve').value === '0';
    el('duracion').options[0].disabled = fijo;  // un texto fijo no da pasadas
    if (fijo && el('duracion').value === 'vez') el('duracion').value = 'segundos';
    el('cajaSegundos').hidden = el('duracion').value !== 'segundos';
    el('verTamano').textContent = el('tamano').value;
  }
  ['mueve', 'duracion', 'tamano'].forEach(function (id) { el(id).oninput = revisarOpciones; });

  function enviarTexto() {
    // La pantalla no tiene tildes ni eñes: las cambia por la letra simple
    var t = el('texto').value.normalize('NFD').replace(/[^ -~]/g, '').trim();
    if (!t) { decir('Escribe un texto'); return; }
    return pedir('/texto?' + new URLSearchParams({
      texto: t, color: el('color').value.slice(1), tamano: el('tamano').value,
      mueve: el('mueve').value, duracion: el('duracion').value, segundos: el('segundos').value
    }));
  }

  // ----- Imagen -----
  var imagen = null;
  function pintarVista() {
    var c = el('vista').getContext('2d');
    c.fillStyle = '#000';
    c.fillRect(0, 0, 320, 170);
    if (!imagen) return;
    var ex = 320 / imagen.width, ey = 170 / imagen.height;
    var e = el('ajuste').value === 'llenar' ? Math.max(ex, ey) : Math.min(ex, ey);
    var w = imagen.width * e, h = imagen.height * e;
    c.drawImage(imagen, (320 - w) / 2, (170 - h) / 2, w, h);
  }
  el('ajuste').onchange = pintarVista;
  el('archivo').onchange = function () {
    var f = el('archivo').files[0];
    if (!f) return;
    var nueva = new Image();
    nueva.onload = function () {
      imagen = nueva;
      pintarVista();
      decir('Imagen lista para subir');
    };
    nueva.onerror = function () { decir('No se puede abrir esa imagen'); };
    nueva.src = URL.createObjectURL(f);
  };
  function enviarImagen() {
    if (!imagen) { decir('Elige antes una imagen'); return; }
    var p = el('vista').getContext('2d').getImageData(0, 0, 320, 170).data;
    var datos = new Uint16Array(320 * 170);  // 2 bytes por pixel, como la pantalla
    for (var i = 0; i < datos.length; i++) {
      datos[i] = ((p[i * 4] & 0xF8) << 8) | ((p[i * 4 + 1] & 0xFC) << 3) | (p[i * 4 + 2] >> 3);
    }
    var envio = new FormData();
    envio.append('imagen', new Blob([datos]), 'imagen.bin');
    return pedir('/imagen', { method: 'POST', body: envio });
  }
  revisarOpciones();
</script>
</body>
</html>
)rawliteral";

// ----- Estado -----

Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas8 lienzo(ANCHO_PANTALLA, ALTO_PANTALLA);  // imagen completa en memoria

enum Modo { MODO_CARA, MODO_PECERA, MODO_IG, MODO_FANTASMA, MODO_TEXTO, MODO_IMAGEN };
int modo = MODO_CARA;

int altoIzq = OJO_ALTO;  // altura actual de cada ojo
int altoDer = OJO_ALTO;
int mirada = 0;          // desplazamiento de la cara: negativo = izquierda
bool haciendoGesto = false;

enum Duracion { UNA_VEZ, SEGUNDOS, BUCLE };
struct Texto {
  String contenido;
  uint16_t color;
  int tamano;
  bool mueve;
  int duracion;
  int segundos;
};
Texto textoActual;           // el que se esta viendo
Texto textoWeb;              // el ultimo que ha llegado del movil
Texto textoBucle;            // el del movil que se ha dejado en bucle
bool textoTemporal = false;  // true: al acabar vuelve a la pantalla de antes
unsigned long textoInicio = 0;

struct Pez {
  float x, y;                // donde esta
  float destinoX, destinoY;  // hacia donde nada
  float velocidad;
  int lado;  // 1 mira a la derecha, -1 a la izquierda
  int color;
};
Pez peces[2] = {
  { 90, 60, 200, 100, 2.0, 1, NARANJA },
  { 230, 110, 80, 50, 1.5, -1, AZUL }
};
int burbujaY = 140;

int fantasmaX = 0;
int fantasmaLado = 1;

// Que hay ahora en la pantalla, para no redibujar de mas
enum Contenido { OTRA_COSA, BANDA_TEXTO, FOTO };
int enPantalla = OTRA_COSA;

const char* ARCHIVO_IMAGEN = "/imagen.bin";
const char* ARCHIVO_NUEVO = "/nueva.bin";
const size_t BYTES_IMAGEN = ANCHO_PANTALLA * ALTO_PANTALLA * 2;
File subida;
size_t subidaBytes = 0;
bool subidaBien = false;

String accionWeb = "";  // lo ultimo que se ha pedido desde el movil

// El servidor normal espera hasta 5 s a cada conexion vacia que abre el movil,
// y mientras tanto no atiende a las demas. Este las descarta enseguida.
class ServidorRapido : public WebServer {
public:
  ServidorRapido(int puerto) : WebServer(puerto) {}

  void atender() {
    for (int i = 0; i < 4; i++) {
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

// ----- Dibujos -----

void dibujarOjo(int x, int alto) {
  int radio = min(alto / 2, 18);
  lienzo.fillRoundRect(x - OJO_ANCHO / 2, OJO_Y - alto / 2, OJO_ANCHO, alto, radio, CARA);
}

void dibujarCara() {
  lienzo.fillScreen(NEGRO);
  dibujarOjo(OJO_IZQ_X + mirada, altoIzq);
  dibujarOjo(OJO_DER_X + mirada, altoDer);
  for (int dx = -45; dx <= 45; dx += 1) {
    lienzo.fillCircle(160 + mirada / 2 + dx, 142 - dx * dx / 80, 4, CARA);
  }
}

void dibujarAlga(int x, int alto) {
  for (int y = 0; y < alto; y += 8) {
    lienzo.fillCircle(x + (y / 8 % 2) * 5, 150 - y, 5, ALGA);
  }
}

void dibujarPez(int x, int y, int lado, int color) {
  lienzo.fillTriangle(x - lado * 14, y, x - lado * 30, y - 12, x - lado * 30, y + 12, color);  // cola
  lienzo.fillTriangle(x - 8, y - 9, x + 8, y - 9, x - lado * 6, y - 19, color);  // aleta
  lienzo.fillRoundRect(x - 20, y - 12, 40, 24, 12, color);  // cuerpo
  lienzo.fillRect(x - 3, y - 12, 6, 24, BLANCO);  // raya
  lienzo.fillCircle(x + lado * 11, y - 3, 4, BLANCO);  // ojo
  lienzo.fillCircle(x + lado * 12, y - 3, 2, NEGRO);
}

void dibujarAgua() {
  lienzo.fillScreen(AGUA);
  lienzo.fillRect(0, 0, 320, 12, AGUA_CLARA);  // superficie
  lienzo.fillRect(0, 150, 320, 20, ARENA);
  dibujarAlga(22, 72);
  dibujarAlga(42, 44);
  dibujarAlga(278, 52);
  dibujarAlga(298, 84);
  lienzo.drawCircle(62, burbujaY, 4, BURBUJA);
  lienzo.drawCircle(70, burbujaY + 22, 3, BURBUJA);
  lienzo.drawCircle(260, burbujaY + 10, 5, BURBUJA);
}

// ----- Movimiento -----

// Nada hacia su destino y, al llegar, elige otro al azar
void moverPez(Pez& pez) {
  float dx = pez.destinoX - pez.x;
  float dy = pez.destinoY - pez.y;
  float distancia = sqrtf(dx * dx + dy * dy);

  if (distancia <= pez.velocidad) {
    pez.destinoX = random(35, 286);
    pez.destinoY = random(35, 135);
    pez.velocidad = random(10, 40) / 10.0;  // de 1 a 3,9 pixeles
    return;
  }

  pez.x += dx / distancia * pez.velocidad;
  pez.y += dy / distancia * pez.velocidad;
  if (dx > 1) pez.lado = 1;
  else if (dx < -1) pez.lado = -1;
}

void dibujarPecera() {
  burbujaY -= 2;
  if (burbujaY < 12) burbujaY = 145;
  dibujarAgua();
  for (Pez& pez : peces) {
    moverPez(pez);
    dibujarPez(int(pez.x), int(pez.y), pez.lado, pez.color);
  }
}

int colorFantasma(char letra) {
  switch (letra) {
    case 'M': return MENTA;
    case 'T': return VERDE_AZULADO;
    case 'W': return BLANCO;
    case 'O': return CORAL;         // bufanda
    case 'D': return CORAL_OSCURO;
    case 'P': return ROSA;          // mofletes
    case 'B': return BOTA;
    default:  return NEGRO;
  }
}

// Camina de lado a lado, con las botas en la ultima fila de la pantalla
void dibujarFantasma() {
  const int LADO = 20 * PIXEL;
  fantasmaX += fantasmaLado * 2;
  if (fantasmaX >= ANCHO_PANTALLA - LADO) fantasmaLado = -1;
  if (fantasmaX <= 0) fantasmaLado = 1;

  int paso = (fantasmaX / 14) % 2;
  int arriba = ALTO_PANTALLA - LADO;
  lienzo.fillScreen(NEGRO);
  for (int fila = 0; fila < 20; fila++) {
    const char* linea = fila < 17 ? FANTASMA_CUERPO[fila] : FANTASMA_PIERNAS[paso][fila - 17];
    for (int col = 0; col < 20; col++) {
      char letra = linea[fantasmaLado == 1 ? col : 19 - col];  // se gira al volver
      if (letra == '.') continue;
      lienzo.fillRect(fantasmaX + col * PIXEL, arriba + fila * PIXEL, PIXEL, PIXEL, colorFantasma(letra));
    }
  }
}

// ----- Pantalla -----

// Envia a la pantalla las filas indicadas del lienzo
void enviarLienzo(int desdeY, int alto) {
  static uint16_t fila[ANCHO_PANTALLA];
  uint8_t* pixeles = lienzo.getBuffer() + desdeY * ANCHO_PANTALLA;

  tft.startWrite();
  tft.setAddrWindow(0, desdeY, ANCHO_PANTALLA, alto);
  for (int y = 0; y < alto; y++) {
    for (int x = 0; x < ANCHO_PANTALLA; x++) {
      fila[x] = paleta[*pixeles++];
    }
    tft.writePixels(fila, ANCHO_PANTALLA);
  }
  tft.endWrite();
}

// Lee la imagen guardada y la envia fila a fila
void mostrarImagen() {
  if (enPantalla == FOTO) return;  // ya se esta viendo
  static uint16_t fila[ANCHO_PANTALLA];
  File archivo = LittleFS.open(ARCHIVO_IMAGEN, "r");
  if (!archivo) return;

  for (int y = 0; y < ALTO_PANTALLA; y++) {
    if (archivo.read((uint8_t*)fila, sizeof(fila)) != sizeof(fila)) break;
    tft.startWrite();
    tft.setAddrWindow(0, y, ANCHO_PANTALLA, 1);
    tft.writePixels(fila, ANCHO_PANTALLA);
    tft.endWrite();
  }
  archivo.close();
  enPantalla = FOTO;
}

void empezarTexto(const Texto& texto) {
  textoActual = texto;
  textoInicio = millis();
  enPantalla = OTRA_COSA;
  int letras = textoActual.contenido.length();
  // Un texto fijo se encoge hasta que cabe en la pantalla
  while (!textoActual.mueve && textoActual.tamano > 1 &&
         letras * 6 * textoActual.tamano > ANCHO_PANTALLA) {
    textoActual.tamano--;
  }
  paleta[TEXTO] = textoActual.color;
}

void ponerModo(int nuevo) {
  modo = nuevo;
  textoTemporal = false;
  enPantalla = OTRA_COSA;
  if (modo == MODO_IG) empezarTexto({ IG_LARGA, AZUL_TEXTO, IG_TAMANO, true, BUCLE, 0 });
  if (modo == MODO_TEXTO) empezarTexto(textoBucle);
}

// Muestra un texto y despues vuelve a la pantalla de antes
void ponerTextoTemporal(const Texto& texto) {
  textoTemporal = true;
  empezarTexto(texto);
}

void mostrarTexto() {
  unsigned long tiempo = millis() - textoInicio;
  int ancho = textoActual.contenido.length() * 6 * textoActual.tamano;
  int alto = 8 * textoActual.tamano;
  int arriba = (ALTO_PANTALLA - alto) / 2;
  int recorrido = ANCHO_PANTALLA + ancho;
  unsigned long avance = (uint64_t)tiempo * VELOCIDAD_TEXTO / 1000;

  bool acabado = (textoActual.duracion == UNA_VEZ && avance >= (unsigned long)recorrido) ||
                 (textoActual.duracion == SEGUNDOS && tiempo >= textoActual.segundos * 1000UL);
  if (acabado) {
    ponerModo(modo);
    return;
  }

  int x = (ANCHO_PANTALLA - ancho) / 2;
  if (textoActual.mueve) x = ANCHO_PANTALLA - int(avance % recorrido);

  lienzo.fillScreen(NEGRO);
  lienzo.setTextSize(textoActual.tamano);
  lienzo.setCursor(x, arriba);
  lienzo.print(textoActual.contenido);

  // La primera vez limpia toda la pantalla; luego basta con la franja del texto
  if (enPantalla == BANDA_TEXTO) enviarLienzo(arriba, alto);
  else enviarLienzo(0, ALTO_PANTALLA);
  enPantalla = BANDA_TEXTO;
}

// Muestra un fotograma de lo que toque y atiende al movil
void dibujarEscena() {
  bool hayTexto = textoTemporal || modo == MODO_IG || modo == MODO_TEXTO;

  if (!haciendoGesto && hayTexto) {
    mostrarTexto();
  } else if (!haciendoGesto && modo == MODO_IMAGEN) {
    mostrarImagen();
  } else {
    if (haciendoGesto || modo == MODO_CARA) dibujarCara();
    else if (modo == MODO_PECERA) dibujarPecera();
    else dibujarFantasma();
    enviarLienzo(0, ALTO_PANTALLA);
    enPantalla = OTRA_COSA;
  }

  servidor.atender();
  delay(1);
}

void esperar(unsigned long ms) {
  unsigned long inicio = millis();
  while (millis() - inicio < ms) {
    dibujarEscena();
  }
}

// ----- Gestos de la cara -----
// Si se esta viendo otra pantalla, la cara sale solo durante el gesto

void cerrarYAbrir(bool losDos, int pausa) {
  haciendoGesto = true;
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
  haciendoGesto = false;
}

void parpadear() {
  cerrarYAbrir(true, 60);
}

void guinar() {
  cerrarYAbrir(false, DURACION_GUINO);
}

// Izquierda, derecha, izquierda y vuelta al centro
void mirarALosLados() {
  const int destinos[] = { -MIRADA, MIRADA, -MIRADA, 0 };
  haciendoGesto = true;
  for (int destino : destinos) {
    while (mirada != destino) {
      mirada += constrain(destino - mirada, -10, 10);
      dibujarEscena();
    }
    if (destino != 0) esperar(DURACION_MIRADA);
  }
  haciendoGesto = false;
}

void pasarIgUnaVez() {
  ponerTextoTemporal({ IG_CLICS, AZUL_TEXTO, IG_TAMANO, true, UNA_VEZ, 0 });
}

// ----- Movil -----
// Aqui solo se apunta lo que se pide; loop() lo hace cuando acaba el gesto

void enviarPagina() {
  servidor.send_P(200, "text/html; charset=utf-8", PAGINA);
}

void responder(int codigo, const char* mensaje) {
  servidor.send(codigo, "text/plain; charset=utf-8", mensaje);
}

void recibirAccion() {
  String tipo = servidor.arg("tipo");
  const char* validas[] = { "guino", "mirar", "ig", "cara", "pecera", "igloop", "fantasma", "imagen" };
  bool valida = false;
  for (const char* v : validas) {
    if (tipo == v) valida = true;
  }

  if (!valida) {
    responder(400, "Acción desconocida");
  } else if (tipo == "imagen" && !LittleFS.exists(ARCHIVO_IMAGEN)) {
    responder(404, "Todavía no hay ninguna imagen guardada");
  } else {
    accionWeb = tipo;
    responder(200, "Hecho");
  }
}

void recibirTexto() {
  String contenido = servidor.arg("texto").substring(0, 50);
  if (contenido.length() == 0) {
    responder(400, "Falta el texto");
    return;
  }

  uint32_t color = strtoul(servidor.arg("color").c_str(), nullptr, 16);
  String duracion = servidor.arg("duracion");
  textoWeb.contenido = contenido;
  textoWeb.color = rgb((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
  textoWeb.tamano = constrain((int)servidor.arg("tamano").toInt(), 1, 20);
  textoWeb.mueve = servidor.arg("mueve") != "0";
  textoWeb.segundos = constrain((int)servidor.arg("segundos").toInt(), 1, 3600);
  if (duracion == "bucle") textoWeb.duracion = BUCLE;
  else if (duracion == "segundos" || !textoWeb.mueve) textoWeb.duracion = SEGUNDOS;
  else textoWeb.duracion = UNA_VEZ;

  accionWeb = "texto";
  responder(200, "Texto enviado");
}

// Se llama muchas veces: la imagen llega a trozos y se guarda en la memoria
void recibirImagen() {
  HTTPUpload& trozo = servidor.upload();

  if (trozo.status == UPLOAD_FILE_START) {
    subidaBytes = 0;
    subida = LittleFS.open(ARCHIVO_NUEVO, "w");
    subidaBien = bool(subida);
  } else if (trozo.status == UPLOAD_FILE_WRITE) {
    subidaBytes += trozo.currentSize;
    if (subidaBytes > BYTES_IMAGEN) subidaBien = false;
    if (subidaBien && subida.write(trozo.buf, trozo.currentSize) != trozo.currentSize) {
      subidaBien = false;
    }
  } else {  // ha terminado o se ha cortado
    if (subida) subida.close();
    if (trozo.status != UPLOAD_FILE_END || subidaBytes != BYTES_IMAGEN) subidaBien = false;
    // Solo cambia la imagen anterior si la nueva ha llegado entera
    if (subidaBien) subidaBien = LittleFS.rename(ARCHIVO_NUEVO, ARCHIVO_IMAGEN);
    else LittleFS.remove(ARCHIVO_NUEVO);
  }
}

void terminarImagen() {
  if (subidaBien) {
    accionWeb = "imagen";
    responder(200, "Imagen guardada");
  } else {
    responder(500, "No se ha podido guardar la imagen");
  }
  subidaBien = false;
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
  servidor.on("/texto", recibirTexto);
  servidor.on("/imagen", HTTP_POST, terminarImagen, recibirImagen);
  servidor.enableDelay(false);
  servidor.begin();
}

void hacerAccionWeb() {
  String accion = accionWeb;
  accionWeb = "";

  if (accion == "guino") guinar();
  else if (accion == "mirar") mirarALosLados();
  else if (accion == "ig") pasarIgUnaVez();
  else if (accion == "cara") ponerModo(MODO_CARA);
  else if (accion == "pecera") ponerModo(MODO_PECERA);
  else if (accion == "igloop") ponerModo(MODO_IG);
  else if (accion == "fantasma") ponerModo(MODO_FANTASMA);
  else if (accion == "imagen") ponerModo(MODO_IMAGEN);
  else if (accion == "texto") {
    if (textoWeb.duracion == BUCLE) {
      textoBucle = textoWeb;
      ponerModo(MODO_TEXTO);
    } else {
      ponerTextoTemporal(textoWeb);
    }
  }
}

// ----- Programa principal -----

// Pulsacion larga: pasa a la siguiente pantalla
void siguienteModo() {
  ponerModo(modo < MODO_FANTASMA ? modo + 1 : MODO_CARA);
  while (digitalRead(BOTON) == LOW) {  // espera a que sueltes el boton
    dibujarEscena();
  }
  esperar(50);  // ignora los rebotes al soltarlo
}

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
  dibujarCara();
  enviarLienzo(0, ALTO_PANTALLA);

  // La primera vez prepara la memoria para imagenes y tarda un poco
  if (!LittleFS.begin(true)) Serial.println("No se ha podido abrir la memoria");
  iniciarWifi();
}

void loop() {
  static unsigned long ultimoParpadeo = 0;
  static unsigned long espera = 2000;

  unsigned long cambio = ultimoCambio;
  unsigned long tiempo = millis() - cambio;  // desde que se pulso o se solto
  bool pulsado = digitalRead(BOTON) == LOW;

  if (clics > 0 && pulsado && tiempo >= PULSACION_LARGA) {
    siguienteModo();
    clics = 0;
    ultimoParpadeo = millis();
  } else if (clics > 0 && !pulsado && tiempo > ESPERA_CLICS) {
    int total = clics;

    if (total == 1) guinar();
    else if (total == 2) mirarALosLados();
    else pasarIgUnaVez();

    clics = 0;  // olvida los clics hechos durante el gesto
    ultimoParpadeo = millis();
  }

  if (accionWeb != "") {
    hacerAccionWeb();
    ultimoParpadeo = millis();
  }

  // Solo parpadea si se ve la cara y no se estan contando clics
  bool seVeLaCara = modo == MODO_CARA && !textoTemporal;
  if (seVeLaCara && clics == 0 && millis() - ultimoParpadeo >= espera) {
    parpadear();
    ultimoParpadeo = millis();
    espera = random(1500, 4000);
  }

  dibujarEscena();
}
