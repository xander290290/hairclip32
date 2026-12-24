#include "Cara.h"

namespace {
// Medidas, en pixeles
const int OJO_ANCHO = 44;
const int OJO_ALTO = 64;
const int OJO_IZQ_X = 100;  // centro del ojo izquierdo
const int OJO_DER_X = 220;  // centro del ojo derecho
const int OJO_Y = 58;       // centro vertical de los dos ojos
const int BOCA_X = 160;     // centro de la boca
const int MIRADA = 30;      // cuanto se mueven los ojos al mirar a un lado

// Toda la cara se dibuja algo mas pequena, centrada, para no tocar los bordes
const float ESCALA = 0.85f;
const int CENTRO_X = 160;      // centro de la pantalla
const int CENTRO_Y = 85;
const int CENTRO_DIBUJO = 78;  // altura del centro de las caras sin encoger

// Flotar: sube y baja suavemente
const float FLOTAR_ALTURA = 6;      // pixeles hacia arriba y hacia abajo
const float FLOTAR_PERIODO = 2400;  // milisegundos por cada vaiven

// Tiempos, en milisegundos
const int DURACION_MIRADA = 400;  // cuanto se queda mirando a cada lado

// Mirada automatica: de vez en cuando mira a un lado y vuelve
const int SOLA_IDA = 350;            // lo que tarda en girar los ojos
const int SOLA_QUIETA = 900;         // lo que se queda mirando
const int SOLA_VUELTA = 350;         // lo que tarda en volver al centro
const int SOLA_ESPERA_MIN = 4000;    // tiempo entre una mirada y la siguiente...
const int SOLA_ESPERA_MAX = 9000;    // ...elegido al azar entre estos dos

const int DURACION_AVISO = 1600;     // cuanto se ve la cara de aviso
}

Cara::Cara(Adafruit_GFX& lienzo, const CaraColores& colores, void (*mostrar)())
  : _lienzo(lienzo), _c(colores), _mostrar(mostrar), _altoOjos(OJO_ALTO) {}

// ----- Encoger y flotar -----
// Todas las piezas pasan por aqui: reciben medidas de la cara a tamano
// completo y las dibujan encogidas y desplazadas por el flotar

int Cara::X(int x) const { return CENTRO_X + lroundf((x - CENTRO_X) * ESCALA); }
int Cara::Y(int y) const { return CENTRO_Y + lroundf((y - CENTRO_DIBUJO) * ESCALA) + _flotar; }
int Cara::L(int largo) const { return max(1L, lroundf(largo * ESCALA)); }

void Cara::circulo(int x, int y, int r, uint16_t color) {
  _lienzo.fillCircle(X(x), Y(y), L(r), color);
}

void Cara::rect(int x, int y, int w, int h, uint16_t color) {
  _lienzo.fillRect(X(x), Y(y), L(w), L(h), color);
}

void Cara::rectRedondo(int x, int y, int w, int h, int r, uint16_t color) {
  int ancho = L(w), alto = L(h);
  _lienzo.fillRoundRect(X(x), Y(y), ancho, alto, min(L(r), min(ancho, alto) / 2), color);
}

void Cara::triangulo(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
  _lienzo.fillTriangle(X(x0), Y(y0), X(x1), Y(y1), X(x2), Y(y2), color);
}

// ----- Piezas -----

void Cara::dibujarOjo(int x, int y, int alto) {
  int radio = min(alto / 2, 18);
  rectRedondo(x - OJO_ANCHO / 2, y - alto / 2, OJO_ANCHO, alto, radio, _c.cara);
}

// Linea gruesa de un punto a otro
void Cara::trazo(int x0, int y0, int x1, int y1, int grosor, uint16_t color) {
  int pasos = max(abs(x1 - x0), abs(y1 - y0));
  if (pasos == 0) pasos = 1;
  for (int i = 0; i <= pasos; i++) {
    circulo(x0 + (x1 - x0) * i / pasos, y0 + (y1 - y0) * i / pasos, grosor, color);
  }
}

// Curva: y es la altura del centro; subida positiva levanta las puntas (sonrisa),
// negativa las baja (boca triste)
void Cara::arco(int x, int y, int ancho, int subida, int grosor, uint16_t color) {
  for (int dx = -ancho; dx <= ancho; dx++) {
    circulo(x + dx, y - subida * dx * dx / (ancho * ancho), grosor, color);
  }
}

// Linea ondulada
void Cara::onda(int x, int y, int ancho, int altura, float paso, float fase, int grosor, uint16_t color) {
  for (int dx = -ancho; dx <= ancho; dx++) {
    circulo(x + dx, y + int(altura * sinf((dx + fase) / paso)), grosor, color);
  }
}

// Ojo en espiral que gira
void Cara::espiral(int x, int y, float giro) {
  for (float a = 0; a < 6 * PI; a += 0.12f) {
    float r = a * 1.5f;
    circulo(x + int(cosf(a + giro) * r), y + int(sinf(a + giro) * r), 3, _c.cara);
  }
}

// ----- Expresiones -----

void Cara::dibujarSonriente(int izq, int der, int boca) {
  dibujarOjo(izq, OJO_Y, _altoOjos);
  dibujarOjo(der, OJO_Y, _altoOjos);
  arco(boca, 142, 45, 25, 4, _c.cara);
}

// Parpados inclinados hacia el centro, cejas fruncidas y boca hacia abajo
void Cara::dibujarEnfadado(int izq, int der, int boca) {
  dibujarOjo(izq, OJO_Y, _altoOjos);
  dibujarOjo(der, OJO_Y, _altoOjos);
  triangulo(izq - 26, 18, izq + 26, 18, izq + 26, 52, _c.fondo);
  triangulo(der + 26, 18, der - 26, 18, der - 26, 52, _c.fondo);
  trazo(izq - 24, 10, izq + 24, 40, 4, _c.cara);
  trazo(der + 24, 10, der - 24, 40, 4, _c.cara);
  arco(boca, 122, 38, -18, 4, _c.cara);
}

// Parpados caidos hacia fuera, cejas levantadas por dentro y una lagrima
void Cara::dibujarTriste(int izq, int der, int boca) {
  dibujarOjo(izq, OJO_Y, _altoOjos);
  dibujarOjo(der, OJO_Y, _altoOjos);
  triangulo(izq - 26, 18, izq + 26, 18, izq - 26, 50, _c.fondo);
  triangulo(der + 26, 18, der - 26, 18, der + 26, 50, _c.fondo);
  trazo(izq - 24, 38, izq + 22, 10, 4, _c.cara);
  trazo(der + 24, 38, der - 22, 10, 4, _c.cara);
  arco(boca, 124, 36, -16, 4, _c.cara);

  int x = izq - 12;
  int y = 100 + (millis() / 25) % 50;  // la lagrima va cayendo
  circulo(x, y, 6, _c.lagrima);
  triangulo(x - 6, y - 1, x + 6, y - 1, x, y - 13, _c.lagrima);
}

// Ojos apretados > <, mejillas verdes, boca ondulada y la cara tiembla
void Cara::dibujarAngustiado(int izq, int der, int boca) {
  int t = (millis() / 70) % 2 == 0 ? 2 : -2;
  izq += t;
  der += t;
  boca += t;
  trazo(izq - 18, 38, izq + 16, 58, 5, _c.cara);
  trazo(izq + 16, 58, izq - 18, 78, 5, _c.cara);
  trazo(der + 18, 38, der - 16, 58, 5, _c.cara);
  trazo(der - 16, 58, der + 18, 78, 5, _c.cara);
  rectRedondo(izq - 42, 100, 34, 14, 7, _c.nauseas);
  rectRedondo(der + 8, 100, 34, 14, 7, _c.nauseas);
  onda(boca, 132, 36, 5, 6.0f, millis() / 60.0f, 4, _c.nauseas);
}

// Ojos en espiral girando y boca ondulada
void Cara::dibujarMareado(int izq, int der, int boca) {
  float giro = millis() / 150.0f;
  espiral(izq, OJO_Y, giro);
  espiral(der, OJO_Y, giro);
  onda(boca, 132, 42, 5, 7.0f, millis() / 80.0f, 4, _c.cara);
}

// Mira hacia arriba a un lado, ceja levantada, boca torcida y puntos de pensar
void Cara::dibujarPensando(int izq, int der, int boca) {
  dibujarOjo(izq + 12, OJO_Y + 2, _altoOjos * 3 / 4);
  dibujarOjo(der + 12, OJO_Y + 2, _altoOjos * 3 / 4);
  trazo(der - 6, 16, der + 30, 8, 3, _c.cara);
  trazo(boca - 6, 136, boca + 34, 126, 4, _c.cara);

  int puntos = (millis() / 450) % 4;  // van saliendo de uno en uno
  if (puntos >= 1) circulo(272, 112, 4, _c.cara);
  if (puntos >= 2) circulo(287, 92, 6, _c.cara);
  if (puntos >= 3) circulo(303, 68, 8, _c.cara);
}

// Ojos cerrados, boca en "o" que respira y zetas
void Cara::dibujarDurmiendo(int izq, int der, int boca) {
  arco(izq, OJO_Y + 8, 22, 12, 3, _c.cara);
  arco(der, OJO_Y + 8, 22, 12, 3, _c.cara);
  int r = (millis() / 900) % 2 == 0 ? 7 : 9;
  circulo(boca, 134, r + 4, _c.cara);
  circulo(boca, 134, r, _c.fondo);

  int zetas = (millis() / 600) % 4;  // van saliendo de una en una
  _lienzo.setTextColor(_c.cara);
  const int zx[] = { 258, 276, 296 };
  const int zy[] = { 30, 12, 0 };
  for (int i = 0; i < zetas; i++) {
    _lienzo.setTextSize(2 + i);
    _lienzo.setCursor(X(zx[i]), Y(zy[i] + (i == 0 ? 10 : 0)));
    _lienzo.print('z');
  }
}

// Ojos medio cerrados con el parpado caido y bostezos de vez en cuando
void Cara::dibujarConSueno(int izq, int der, int boca) {
  for (int x : { izq, der }) {
    dibujarOjo(x, OJO_Y, _altoOjos);
    rect(x - OJO_ANCHO / 2, 0, OJO_ANCHO, OJO_Y + 2, _c.fondo);  // tapa la mitad de arriba
    trazo(x - 24, OJO_Y - 6, x + 24, OJO_Y - 6, 3, _c.cara);  // parpado
  }

  unsigned long ciclo = millis() % 5000;
  if (ciclo < 1500) {  // bosteza
    int alto = 10 + int(26 * sinf(PI * ciclo / 1500.0f));
    rectRedondo(boca - 15, 132 - alto / 2, 30, alto, min(alto / 2, 15), _c.cara);
  } else {
    rectRedondo(boca - 16, 128, 32, 8, 4, _c.cara);
  }
}

void Cara::avisar(int n) {
  _contadorAviso = n;
  _avisoHasta = millis() + DURACION_AVISO;
}

// Numero grande a la derecha de la cara, que flota con ella
void Cara::dibujarNumero(int n) {
  String s = String(n);
  int tam = 5;
  int ancho = (int)s.length() * 6 * tam;
  _lienzo.setTextSize(tam);
  _lienzo.setTextColor(_c.cara);
  _lienzo.setCursor(312 - ancho, 65 + _flotar);  // pegado a la derecha
  _lienzo.print(s);
}

// Cara de aviso: cejas levantadas, ojos muy abiertos y boca de sorpresa
void Cara::dibujarAviso(int izq, int der, int boca) {
  arco(izq, OJO_Y - 32, 18, 7, 3, _c.cara);  // cejas levantadas
  arco(der, OJO_Y - 32, 18, 7, 3, _c.cara);
  dibujarOjo(izq, OJO_Y + 2, OJO_ALTO);
  dibujarOjo(der, OJO_Y + 2, OJO_ALTO);
  circulo(boca, 130, 14, _c.cara);   // boca abierta
  circulo(boca, 130, 8, _c.fondo);
}

void Cara::dibujar() {
  _lienzo.fillScreen(_c.fondo);
  _flotar = lroundf(FLOTAR_ALTURA * sinf(2 * PI * (millis() % (unsigned long)FLOTAR_PERIODO) / FLOTAR_PERIODO));

  // Con numero (aviso o contador) la cara se queda centrada, sin mirar a los lados
  bool conNumero = avisando() || _expresion == CONTADOR;
  int mirada = _mirada + (conNumero ? 0 : miradaSola());
  int izq = OJO_IZQ_X + mirada;
  int der = OJO_DER_X + mirada;
  int boca = BOCA_X + mirada / 2;

  if (avisando()) {  // tapa cualquier expresion durante el aviso
    dibujarAviso(izq, der, boca);
    dibujarNumero(_contadorAviso);
    return;
  }

  switch (_expresion) {
    case ENFADADO:   dibujarEnfadado(izq, der, boca); break;
    case TRISTE:     dibujarTriste(izq, der, boca); break;
    case ANGUSTIADO: dibujarAngustiado(izq, der, boca); break;
    case MAREADO:    dibujarMareado(izq, der, boca); break;
    case PENSANDO:   dibujarPensando(izq, der, boca); break;
    case DURMIENDO:  dibujarDurmiendo(izq, der, boca); break;
    case CON_SUENO:  dibujarConSueno(izq, der, boca); break;
    case CONTADOR:   dibujarSonriente(izq, der, boca); dibujarNumero(_contador); break;
    default:         dibujarSonriente(izq, der, boca); break;
  }
}

void Cara::siguienteExpresion() {
  _expresion = Expresion((_expresion + 1) % TOTAL_EXPRESIONES);
}

// ----- Gestos -----

// Gira suavemente hacia un lado, se queda un momento y vuelve al centro.
// No para el programa: se calcula en cada fotograma segun el tiempo
int Cara::miradaSola() {
  unsigned long ahora = millis();
  if (_ladoSolo == 0) {
    // Dormida no mira, y durante un gesto tampoco
    if (ahora < _proximaSola || _haciendoGesto || _expresion == DURMIENDO) return 0;
    _ladoSolo = random(2) == 0 ? -1 : 1;
    _inicioSolo = ahora;
  }

  unsigned long t = ahora - _inicioSolo;
  float giro;  // de 0 (centro) a 1 (mirando del todo)
  if (t < SOLA_IDA) {
    giro = (1 - cosf(PI * t / SOLA_IDA)) / 2;
  } else if (t < SOLA_IDA + SOLA_QUIETA) {
    giro = 1;
  } else if (t < SOLA_IDA + SOLA_QUIETA + SOLA_VUELTA) {
    giro = (1 + cosf(PI * (t - SOLA_IDA - SOLA_QUIETA) / SOLA_VUELTA)) / 2;
  } else {
    _ladoSolo = 0;
    _proximaSola = ahora + random(SOLA_ESPERA_MIN, SOLA_ESPERA_MAX);
    return 0;
  }
  return lroundf(_ladoSolo * MIRADA * giro);
}

void Cara::esperar(unsigned long ms) {
  unsigned long inicio = millis();
  while (millis() - inicio < ms) {
    _mostrar();
  }
}

void Cara::parpadear() {
  // Con los ojos cerrados, apretados o en espiral no se parpadea
  if (_expresion == ANGUSTIADO || _expresion == MAREADO || _expresion == DURMIENDO) return;

  _haciendoGesto = true;
  for (int alto = OJO_ALTO - 14; alto >= 6; alto -= 14) {  // cerrar
    _altoOjos = alto;
    _mostrar();
  }
  esperar(60);
  for (int alto = 22; alto <= OJO_ALTO; alto += 14) {  // abrir
    _altoOjos = alto;
    _mostrar();
  }
  _altoOjos = OJO_ALTO;
  _haciendoGesto = false;
}

// Izquierda, derecha, izquierda y vuelta al centro
void Cara::mirarALosLados() {
  const int destinos[] = { -MIRADA, MIRADA, -MIRADA, 0 };
  _haciendoGesto = true;
  _ladoSolo = 0;  // corta la mirada automatica si estaba a medias
  for (int destino : destinos) {
    while (_mirada != destino) {
      _mirada += constrain(destino - _mirada, -10, 10);
      _mostrar();
    }
    if (destino != 0) esperar(DURACION_MIRADA);
  }
  _haciendoGesto = false;
  _proximaSola = millis() + random(SOLA_ESPERA_MIN, SOLA_ESPERA_MAX);
}
