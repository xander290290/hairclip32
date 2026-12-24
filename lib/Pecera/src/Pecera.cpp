#include "Pecera.h"

namespace {
// La pantalla se divide en cuadrados de PIXEL x PIXEL: 64 columnas y 34 filas
const int PIXEL = 5;
const int COLUMNAS = 64;
const int FILA_ARENA = 30;  // de aqui hacia abajo es arena

// Pez mirando a la derecha; cada letra es un cuadrado de color
// O: color del pez  W: raya blanca  E: ojo  K: pupila
const int PEZ_COLUMNAS = 11;
const int PEZ_FILAS = 6;
const char* const PEZ[PEZ_FILAS] = {
  "....OOO....",
  "O..OOWOOOO.",
  "OOOOOWOOEKO",
  "OOOOOWOOOOO",
  "O..OOWOOOO.",
  ".....OO....",
};
}

Pecera::Pecera(Adafruit_GFX& lienzo, const PeceraColores& colores)
  : _lienzo(lienzo), _c(colores) {
  _peces[0] = { 90, 60, 200, 100, 2.0, 1, colores.pez1 };
  _peces[1] = { 230, 110, 80, 50, 1.5, -1, colores.pez2 };
}

void Pecera::bloque(int columna, int fila, uint16_t color) {
  _lienzo.fillRect(columna * PIXEL, fila * PIXEL, PIXEL, PIXEL, color);
}

// Nada hacia su destino y, al llegar, elige otro al azar
void Pecera::moverPez(Pez& pez) {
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

// Columna de cuadrados en zigzag que se mece con el tiempo
void Pecera::dibujarAlga(int columna, int alto, int balanceo) {
  for (int i = 0; i < alto; i++) {
    int c = columna + (i / 2 + balanceo) % 2;
    bloque(c, FILA_ARENA - 1 - i, _c.alga);
    bloque(c + 1, FILA_ARENA - 1 - i, _c.alga);
  }
}

// Grande: un rombo hueco de 3x3 cuadrados; pequena: un solo cuadrado
void Pecera::dibujarBurbuja(int columna, int fila, bool grande) {
  if (!grande) {
    bloque(columna, fila, _c.burbuja);
    return;
  }
  bloque(columna, fila - 1, _c.burbuja);
  bloque(columna - 1, fila, _c.burbuja);
  bloque(columna + 1, fila, _c.burbuja);
  bloque(columna, fila + 1, _c.burbuja);
}

void Pecera::dibujarPez(const Pez& pez) {
  int izquierda = int(pez.x) / PIXEL - PEZ_COLUMNAS / 2;
  int arriba = int(pez.y) / PIXEL - PEZ_FILAS / 2;
  for (int fila = 0; fila < PEZ_FILAS; fila++) {
    for (int col = 0; col < PEZ_COLUMNAS; col++) {
      char letra = PEZ[fila][pez.lado == 1 ? col : PEZ_COLUMNAS - 1 - col];  // se gira al volver
      if (letra == '.') continue;
      uint16_t color = pez.color;
      if (letra == 'W' || letra == 'E') color = _c.blanco;
      else if (letra == 'K') color = _c.negro;
      bloque(izquierda + col, arriba + fila, color);
    }
  }
}

void Pecera::dibujarAgua() {
  _lienzo.fillScreen(_c.agua);

  // Superficie con olas que avanzan
  int ola = millis() / 300;
  for (int col = 0; col < COLUMNAS; col++) {
    bloque(col, 0, _c.aguaClara);
    bloque(col, 1, _c.aguaClara);
    if ((col + ola) / 3 % 2 == 0) bloque(col, 2, _c.aguaClara);
  }

  // Arena con el borde irregular
  _lienzo.fillRect(0, FILA_ARENA * PIXEL, COLUMNAS * PIXEL, 170 - FILA_ARENA * PIXEL, _c.arena);
  for (int col = 0; col < COLUMNAS; col++) {
    if (col * 7 % 11 < 4) bloque(col, FILA_ARENA - 1, _c.arena);
  }

  int balanceo = millis() / 600;
  dibujarAlga(4, 14, balanceo);
  dibujarAlga(8, 9, balanceo + 1);
  dibujarAlga(55, 10, balanceo);
  dibujarAlga(59, 17, balanceo + 1);

  int fila = _burbujaY / PIXEL;
  dibujarBurbuja(12, fila, true);
  dibujarBurbuja(14, fila + 4, false);
  dibujarBurbuja(52, fila + 2, true);
}

void Pecera::dibujar() {
  _burbujaY -= 2;
  if (_burbujaY < 12) _burbujaY = 145;
  dibujarAgua();
  for (Pez& pez : _peces) {
    moverPez(pez);
    dibujarPez(pez);
  }
}
