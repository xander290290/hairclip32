#include "Tirador.h"

namespace {
constexpr uint16_t rgb(int r, int g, int b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Posicion de cada color dentro de Tirador::PALETA (mismo orden)
enum Color { PARED, PARED_RAYA, BARRA, BARRA_CLARA, BARRA_SOMBRA,
             BOTELLA_VERDE, BOTELLA_MARRON, BOTELLA_AZUL, ETIQUETA,
             METAL, METAL_CLARO, MANETA,
             CERVEZA, CERVEZA_OSCURA, ESPUMA, AMARILLO, CRISTAL, BRILLO,
             ROJO, VERDE, PANEL, TEXTO_SUAVE, NARANJA, APAGADO, AZULADO,
             SOMBRA_TITULO };

const int CX = 130;       // centro del vaso durante el juego
const int SUELO = 142;    // altura de la barra
const int PANEL_X = 202;  // marcador de la derecha

// Llenado: el grifo echa siempre la misma cantidad de cerveza por segundo,
// asi que en un vaso ancho el nivel sube mas despacio que en uno estrecho
const float CAUDAL = 1200;      // pixeles cuadrados por segundo al empezar
const float PUNTOS_DOBLE = 200; // con estos puntos sale el doble de rapido...
const float CAUDAL_MAXIMO = 3;  // ...hasta como mucho el triple

const int PERFECTO_PX = 2;      // distancia a la linea que cuenta como perfecto
const int ESPUMA_PX = 6;        // grosor de la capa de espuma
const int VIDAS = 3;
}

const uint16_t Tirador::PALETA[Tirador::NUM_COLORES] = {
  rgb(43, 26, 18), rgb(51, 32, 15), rgb(122, 74, 34), rgb(168, 106, 52), rgb(90, 53, 24),
  rgb(47, 122, 74), rgb(138, 74, 26), rgb(61, 111, 143), rgb(232, 217, 176),
  rgb(154, 163, 173), rgb(195, 203, 211), rgb(212, 70, 46),
  rgb(240, 160, 32), rgb(217, 135, 11), rgb(255, 243, 214), rgb(255, 211, 106),
  rgb(216, 238, 248), rgb(250, 214, 150),
  rgb(255, 90, 114), rgb(95, 224, 138), rgb(26, 15, 10), rgb(201, 162, 122),
  rgb(255, 138, 61), rgb(74, 42, 26), rgb(143, 179, 201),
  rgb(122, 61, 16)
};

Tirador::Tirador(Adafruit_GFX& lienzo, uint8_t primerColor)
  : _lienzo(lienzo), _primerColor(primerColor) {}

void Tirador::begin() {
  _memoria.begin("tirador");
  _record = _memoria.getInt("record", 0);
}

void Tirador::reiniciar() {
  _estado = INICIO;
  _vaso = PINTA;
  _cambio = millis();
}

// ----- Forma de los vasos -----

int Tirador::altura() const {
  switch (_vaso) {
    case TUBO:  return 100;
    case ANCHO: return 58;
    case COPA:  return 66;
    case JARRA: return 78;
    default:    return 92;  // pinta
  }
}

int Tirador::fondo() const {
  return _vaso == COPA ? SUELO - 22 : SUELO - 3;  // la copa tiene pie
}

int Tirador::mitad(int h) const {
  int alto = altura();
  h = constrain(h, 0, alto);
  switch (_vaso) {
    case TUBO:  return 13;
    case ANCHO: return 27;
    case COPA:  return 8 + int(22 * sinf(PI * (0.15f + 0.75f * h / alto)));  // panzuda
    case JARRA: return 24;
    default:    return 19 + 5 * h / alto;  // pinta: se ensancha hacia arriba
  }
}

// La franja buena se estrecha con la racha
int Tirador::tolerancia() const {
  return max(3, 8 - _racha / 2);
}

// ----- Juego -----

void Tirador::nuevaRonda() {
  int vaso;
  do {
    vaso = random(TOTAL_VASOS);
  } while (vaso == _vaso);  // siempre cambia de vaso
  _vaso = vaso;
  _nivel = 0;
  _tope = random(altura() * 45 / 100, altura() * 88 / 100 + 1);
  _estado = LISTO;
  _cambio = millis();
}

void Tirador::cerrarGrifo() {
  float diferencia = _nivel - _tope;
  float distancia = fabsf(diferencia);
  _ganados = 0;
  if (distancia <= PERFECTO_PX) {
    _resultado = PERFECTO;
    _racha++;
    _ganados = 10 * _racha;
  } else if (distancia <= tolerancia()) {
    _resultado = BIEN;
    _racha++;
    _ganados = 5 * _racha;
  } else {
    _resultado = diferencia > 0 ? PASADO : CORTO;
    _racha = 0;
    _vidas--;
  }
  _puntos += _ganados;
  if (_puntos > _record) _record = _puntos;
  _estado = RESULTADO;
  _cambio = millis();
}

void Tirador::pulsar() {
  unsigned long ahora = millis();
  switch (_estado) {
    case INICIO:
      _puntos = 0;
      _racha = 0;
      _vidas = VIDAS;
      nuevaRonda();
      break;
    case LISTO:
      _estado = SIRVIENDO;
      _cambio = ahora;
      break;
    case SIRVIENDO:
      cerrarGrifo();
      break;
    case RESULTADO:
      if (ahora - _cambio < 400) return;  // evita pasar sin ver el resultado
      if (_vidas > 0) {
        nuevaRonda();
      } else {
        _estado = FIN;
        _cambio = ahora;
        if (_puntos > _memoria.getInt("record", 0)) _memoria.putInt("record", _puntos);
      }
      break;
    case FIN:
      if (ahora - _cambio < 600) return;
      _puntos = 0;
      _racha = 0;
      _vidas = VIDAS;
      nuevaRonda();
      break;
  }
}

void Tirador::mover() {
  // Segundos desde el fotograma anterior, para ir igual de rapido siempre
  float segundos = min((millis() - _tiempo) / 1000.0f, 0.05f);
  _tiempo = millis();
  if (_estado != SIRVIENDO) return;

  float rapidez = min(CAUDAL_MAXIMO, 1 + _puntos / PUNTOS_DOBLE);
  float ancho = 2 * mitad(int(_nivel));
  _nivel += CAUDAL * rapidez * segundos / ancho;

  if (_nivel >= altura()) {  // se desborda
    _nivel = altura();
    _resultado = DESBORDADO;
    _ganados = 0;
    _racha = 0;
    _vidas--;
    _estado = RESULTADO;
    _cambio = millis();
  }
}

// ----- Dibujos -----

void Tirador::dibujarBar() {
  _lienzo.fillScreen(color(PARED));
  for (int y = 12; y < SUELO; y += 24) {
    _lienzo.fillRect(0, y, 320, min(12, SUELO - y), color(PARED_RAYA));
  }

  // Estante con botellas
  _lienzo.fillRect(8, 96, 80, 4, color(BARRA_SOMBRA));
  _lienzo.fillRect(16, 70, 12, 26, color(BOTELLA_VERDE));
  _lienzo.fillRect(19, 60, 6, 10, color(BOTELLA_VERDE));
  _lienzo.fillRect(16, 78, 12, 8, color(ETIQUETA));
  _lienzo.fillRect(40, 66, 14, 30, color(BOTELLA_MARRON));
  _lienzo.fillRect(44, 56, 6, 10, color(BOTELLA_MARRON));
  _lienzo.fillRect(40, 76, 14, 9, color(ETIQUETA));
  _lienzo.fillRect(66, 74, 12, 22, color(BOTELLA_AZUL));
  _lienzo.fillRect(69, 64, 6, 10, color(BOTELLA_AZUL));
  _lienzo.fillRect(66, 80, 12, 7, color(ETIQUETA));

  // Barra
  _lienzo.fillRect(0, SUELO, 320, 28, color(BARRA));
  _lienzo.fillRect(0, SUELO, 320, 4, color(BARRA_CLARA));
  _lienzo.fillRect(0, SUELO + 4, 320, 1, color(BARRA_SOMBRA));
}

void Tirador::dibujarGrifo(bool abierto) {
  _lienzo.fillRect(CX - 38, 0, 76, 6, color(METAL));
  _lienzo.fillRect(CX - 4, 6, 8, 20, color(METAL_CLARO));
  _lienzo.fillRect(CX - 2, 26, 4, 8, color(METAL));
  _lienzo.fillRect(CX - 18, 14, 14, 4, color(METAL));
  if (abierto) {
    _lienzo.fillRect(CX - 30, 6, 8, 22, color(MANETA));  // maneta bajada
    int hasta = fondo() - int(_nivel);  // el chorro llega hasta la espuma
    if (hasta > 34) _lienzo.fillRect(CX - 1, 34, 3, hasta - 34, color(CERVEZA));
  } else {
    _lienzo.fillRect(CX - 26, 0, 8, 22, color(MANETA));  // maneta subida
  }
}

// Rellena el vaso fila a fila: cerveza oscura al fondo, clara y espuma arriba
void Tirador::dibujarCerveza(float nivel) {
  int f = fondo();
  int n = int(nivel);
  int espuma = min(ESPUMA_PX, n);
  for (int h = 0; h < n; h++) {
    int w = mitad(h);
    int c = h >= n - espuma ? ESPUMA : (h < altura() / 6 ? CERVEZA_OSCURA : CERVEZA);
    _lienzo.fillRect(_cx - w, f - h, 2 * w, 1, color(c));
  }
  if (n > 3) {  // bultos de la espuma
    int w = mitad(n);
    for (int x = _cx - w + 3; x <= _cx + w - 3; x += 8) {
      _lienzo.fillCircle(x, f - n + 1, 2, color(ESPUMA));
    }
  }

  // Burbujas que suben
  int alto = n - espuma;
  if (alto > 6) {
    for (int i = 0; i < 4; i++) {
      int h = 2 + (millis() / 40 + i * 17) % (alto - 4);
      int w = mitad(h);
      int x = _cx - w + 2 + (i * 29 + 7) % max(1, 2 * w - 6);
      _lienzo.fillRect(x, f - h, 2, 2, color(AMARILLO));
    }
  }
}

void Tirador::dibujarVaso() {
  int f = fondo();
  int alto = altura();
  for (int h = 0; h < alto; h++) {
    int w = mitad(h);
    _lienzo.fillRect(_cx - w - 2, f - h, 2, 1, color(CRISTAL));
    _lienzo.fillRect(_cx + w, f - h, 2, 1, color(CRISTAL));
    if (h >= 6 && h < alto - 8) _lienzo.fillRect(_cx - w + 3, f - h, 2, 1, color(BRILLO));
  }
  int w0 = mitad(0);
  _lienzo.fillRect(_cx - w0 - 2, f + 1, 2 * w0 + 4, 2, color(CRISTAL));

  if (_vaso == COPA) {  // pie
    _lienzo.fillRect(_cx - 2, f + 3, 4, SUELO - 3 - (f + 3), color(CRISTAL));
    _lienzo.fillRect(_cx - 16, SUELO - 3, 32, 3, color(CRISTAL));
  } else if (_vaso == JARRA) {  // asa
    int x = _cx + mitad(0) + 2;
    int arriba = f - alto;
    _lienzo.fillRect(x, arriba + 12, 12, 3, color(CRISTAL));
    _lienzo.fillRect(x + 9, arriba + 12, 3, 40, color(CRISTAL));
    _lienzo.fillRect(x, arriba + 49, 12, 3, color(CRISTAL));
  }
}

// Espuma que rebosa por encima, gotea por los lados y deja un charco
void Tirador::dibujarDerrame() {
  int arriba = fondo() - altura();
  int w = mitad(altura());
  _lienzo.fillRect(_cx - w - 2, arriba - 6, 2 * w + 4, 8, color(ESPUMA));
  for (int x = _cx - w; x <= _cx + w; x += 9) {
    _lienzo.fillCircle(x, arriba - 6, 5, color(ESPUMA));
  }
  _lienzo.fillRect(_cx - w - 5, arriba, 3, 40, color(ESPUMA));
  _lienzo.fillCircle(_cx - w - 4, arriba + 41, 2, color(ESPUMA));
  _lienzo.fillRect(_cx + w + 2, arriba, 3, 60, color(ESPUMA));
  _lienzo.fillCircle(_cx + w + 3, arriba + 61, 2, color(ESPUMA));
  _lienzo.fillRoundRect(_cx - 36, SUELO + 1, 72, 5, 2, color(CERVEZA));
  _lienzo.fillRect(_cx - 26, SUELO + 2, 10, 2, color(ESPUMA));
  _lienzo.fillRect(_cx + 16, SUELO + 3, 12, 2, color(ESPUMA));
}

// Linea discontinua del tope con una flecha y la franja buena a los lados
void Tirador::dibujarTope() {
  int y = fondo() - _tope;
  int w = mitad(_tope);
  int tol = tolerancia();
  int izq = _cx - w - 8;
  int der = _cx + w + 8;

  for (int lado : { _cx - w - 7, _cx + w + 4 }) {
    _lienzo.fillRect(lado, y - tol, 3, 2 * tol + 1, color(VERDE));
  }
  for (int x = izq; x < der; x += 7) {
    _lienzo.fillRect(x, y - 1, min(4, der - x), 2, color(ROJO));
  }
  _lienzo.fillTriangle(izq - 6, y - 4, izq, y, izq - 6, y + 4, color(ROJO));

  _lienzo.setTextSize(1);
  _lienzo.setTextColor(color(ROJO));
  _lienzo.setCursor(_cx + w + (_vaso == JARRA ? 18 : 10), y - 3);
  _lienzo.print("TOPE");
}

void Tirador::dibujarMarcador() {
  _lienzo.fillRoundRect(PANEL_X, 8, 110, 118, 6, color(PANEL));
  _lienzo.drawRoundRect(PANEL_X, 8, 110, 118, 6, color(BARRA_SOMBRA));
  _lienzo.drawRoundRect(PANEL_X + 1, 9, 108, 116, 5, color(BARRA_SOMBRA));

  int x = PANEL_X + 10;
  _lienzo.setTextSize(1);
  _lienzo.setTextColor(color(TEXTO_SUAVE));
  _lienzo.setCursor(x, 16);
  _lienzo.print("PUNTOS");
  _lienzo.setCursor(x, 50);
  _lienzo.print("RACHA");

  _lienzo.setTextSize(2);
  _lienzo.setTextColor(color(AMARILLO));
  _lienzo.setCursor(x, 28);
  _lienzo.print(_puntos);
  _lienzo.setTextColor(color(NARANJA));
  _lienzo.setCursor(x, 62);
  _lienzo.print("x");
  _lienzo.print(_racha);

  for (int i = 0; i < 5; i++) {  // barritas de la racha
    _lienzo.fillRect(x + i * 16, 82, 12, 6, color(i < _racha ? NARANJA : APAGADO));
  }
  for (int i = 0; i < VIDAS; i++) {  // vidas: jarritas llenas o vacias
    bool llena = i < _vidas;
    int vx = x + i * 16;
    _lienzo.fillRect(vx, 96, 7, 3, color(llena ? ESPUMA : APAGADO));
    _lienzo.fillRect(vx, 99, 7, 6, color(llena ? CERVEZA : APAGADO));
    _lienzo.fillRect(vx + 7, 99, 2, 4, color(llena ? CRISTAL : APAGADO));
  }

  _lienzo.setTextSize(1);
  _lienzo.setTextColor(color(AZULADO));
  _lienzo.setCursor(x, 113);
  _lienzo.print("RECORD ");
  _lienzo.print(_record);
}

void Tirador::dibujarAviso() {
  bool acierto = _resultado == PERFECTO || _resultado == BIEN;
  int borde = acierto ? VERDE : ROJO;
  _lienzo.fillRoundRect(24, 98, 272, 40, 6, color(PANEL));
  _lienzo.drawRoundRect(24, 98, 272, 40, 6, color(borde));
  _lienzo.drawRoundRect(25, 99, 270, 38, 5, color(borde));

  const char* titulo = "TE PASASTE";
  if (_resultado == PERFECTO) titulo = "PERFECTO!";
  else if (_resultado == BIEN) titulo = "BIEN!";
  else if (_resultado == CORTO) titulo = "TE QUEDASTE CORTO";
  escribirCentrado(titulo, 160, 105, 2, borde);

  if (acierto) {
    escribirCentrado("+" + String(_ganados) + "   RACHA x" + String(_racha), 160, 125, 1, AMARILLO);
  } else {
    escribirCentrado(_vidas > 0 ? "RACHA PERDIDA" : "SIN VIDAS", 160, 125, 1, TEXTO_SUAVE);
  }
  escribirCentrado(_vidas > 0 ? "PULSA: OTRA CANA" : "PULSA: VER PUNTOS", 160, 155, 1, ESPUMA);
}

void Tirador::dibujarInicio() {
  dibujarBar();
  // Una pinta llena en el centro
  int vaso = _vaso;
  _vaso = PINTA;
  _cx = 160;
  dibujarCerveza(altura() - 8);
  dibujarVaso();
  _cx = CX;
  _vaso = vaso;

  escribirCentrado("TIRADOR", 161, 15, 3, SOMBRA_TITULO);
  escribirCentrado("TIRADOR", 160, 13, 3, AMARILLO);
  String record = "RECORD " + String(_record);
  _lienzo.setTextSize(1);
  _lienzo.setTextColor(color(AZULADO));
  _lienzo.setCursor(312 - record.length() * 6, 4);
  _lienzo.print(record);
  escribirCentrado("PULSA PARA SERVIR", 160, 155, 1, ESPUMA);
}

void Tirador::dibujarFin() {
  dibujarBar();
  _lienzo.fillRoundRect(50, 26, 220, 110, 10, color(PANEL));
  _lienzo.drawRoundRect(50, 26, 220, 110, 10, color(BARRA_CLARA));
  escribirCentrado("FIN DEL TURNO", 160, 38, 2, AMARILLO);
  escribirCentrado("Puntos: " + String(_puntos), 160, 64, 2, ESPUMA);
  escribirCentrado("Record: " + String(_record), 160, 90, 1, AZULADO);
  if (_puntos > 0 && _puntos >= _record) escribirCentrado("NUEVO RECORD!", 160, 104, 1, VERDE);
  escribirCentrado("Pulsa para repetir", 160, 120, 1, TEXTO_SUAVE);
}

void Tirador::escribirCentrado(const String& texto, int cx, int y, int tamano, int c) {
  _lienzo.setTextSize(tamano);
  _lienzo.setTextColor(color(c));
  _lienzo.setCursor(cx - (int)texto.length() * 3 * tamano, y);
  _lienzo.print(texto);
}

void Tirador::dibujar() {
  mover();
  if (_estado == INICIO) {
    dibujarInicio();
    return;
  }
  if (_estado == FIN) {
    dibujarFin();
    return;
  }

  dibujarBar();
  dibujarGrifo(_estado == SIRVIENDO);
  dibujarCerveza(_nivel);
  dibujarVaso();
  if (_estado == RESULTADO && _resultado == DESBORDADO) dibujarDerrame();
  dibujarTope();
  dibujarMarcador();

  if (_estado == LISTO) escribirCentrado("PULSA: SERVIR", 257, 155, 1, ESPUMA);
  else if (_estado == SIRVIENDO) escribirCentrado("PULSA: PARAR", 257, 155, 1, ESPUMA);
  else if (_estado == RESULTADO) {
    if (_resultado == PERFECTO && (millis() / 200) % 2 == 0) {  // destellos
      int y = fondo() - _tope;
      for (int x : { _cx - 36, _cx + 32 }) {
        _lienzo.fillRect(x, y - 16, 2, 6, color(AMARILLO));
        _lienzo.fillRect(x - 2, y - 14, 6, 2, color(AMARILLO));
      }
    }
    dibujarAviso();
  }
}
