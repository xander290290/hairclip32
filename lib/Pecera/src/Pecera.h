// Pecera en pixel art: dos peces que nadan al azar entre algas y burbujas.
// Pensada para una pantalla de 320x170. Dibuja en el lienzo que se le pase;
// enviarlo a la pantalla es cosa de quien lo usa.
#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>

// En un lienzo con paleta (GFXcanvas8) son posiciones de la paleta;
// en uno normal, colores RGB565
struct PeceraColores {
  uint16_t agua, aguaClara, arena, alga, burbuja;
  uint16_t blanco, negro;  // raya y ojos de los peces
  uint16_t pez1, pez2;
};

class Pecera {
public:
  Pecera(Adafruit_GFX& lienzo, const PeceraColores& colores);

  void dibujar();  // mueve los peces y pinta un fotograma en el lienzo

private:
  struct Pez {
    float x, y;                // donde esta, en pixeles de la pantalla
    float destinoX, destinoY;  // hacia donde nada
    float velocidad;
    int lado;  // 1 mira a la derecha, -1 a la izquierda
    uint16_t color;
  };

  void bloque(int columna, int fila, uint16_t color);  // un cuadrado de la cuadricula
  void moverPez(Pez& pez);
  void dibujarAgua();
  void dibujarAlga(int columna, int alto, int balanceo);
  void dibujarBurbuja(int columna, int fila, bool grande);
  void dibujarPez(const Pez& pez);

  Adafruit_GFX& _lienzo;
  PeceraColores _c;
  Pez _peces[2];
  int _burbujaY = 140;
};
