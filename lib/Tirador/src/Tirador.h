// Minijuego: Tirador. Hay que servir cerveza hasta la linea del tope.
// Una pulsacion abre el grifo y otra lo cierra. Acertar sube la racha y los
// puntos; pasarse o quedarse corto quita una vida. Con 3 fallos se acaba.
// El vaso cambia de forma en cada ronda: donde es ancho la cerveza sube mas
// despacio. Cuantos mas puntos, mas rapido sale la cerveza.
//
// Pensado para una pantalla de 320x170 con un lienzo de paleta (GFXcanvas8).
// Usa sus propios colores: copia Tirador::PALETA en tu paleta a partir de la
// posicion que le pases al crearlo (ver main.cpp).
#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Preferences.h>

class Tirador {
public:
  static const int NUM_COLORES = 26;
  static const uint16_t PALETA[NUM_COLORES];  // colores RGB565

  // primerColor: posicion de la paleta donde empiezan los colores del juego
  Tirador(Adafruit_GFX& lienzo, uint8_t primerColor);

  void begin();      // lee el record guardado
  void reiniciar();  // vuelve a la pantalla de inicio
  void pulsar();     // cada pulsacion del boton
  void dibujar();    // mueve el juego y pinta un fotograma en el lienzo

  int puntos() const { return _puntos; }
  int record() const { return _record; }

private:
  enum Estado { INICIO, LISTO, SIRVIENDO, RESULTADO, FIN };
  enum Vaso { PINTA, TUBO, ANCHO, COPA, JARRA, TOTAL_VASOS };
  enum Resultado { PERFECTO, BIEN, PASADO, DESBORDADO, CORTO };

  uint8_t color(int c) const { return _primerColor + c; }

  void nuevaRonda();
  void cerrarGrifo();
  void mover();

  // Forma del vaso
  int altura() const;        // alto por dentro, en pixeles
  int fondo() const;         // altura en pantalla del fondo por dentro
  int mitad(int h) const;    // medio ancho por dentro a h pixeles del fondo
  int tolerancia() const;    // medio alto de la franja buena

  // Dibujos
  void dibujarBar();
  void dibujarGrifo(bool abierto);
  void dibujarVaso();
  void dibujarCerveza(float nivel);
  void dibujarDerrame();
  void dibujarTope();
  void dibujarMarcador();
  void dibujarAviso();
  void dibujarInicio();
  void dibujarFin();
  void escribirCentrado(const String& texto, int cx, int y, int tamano, int c);

  Adafruit_GFX& _lienzo;
  uint8_t _primerColor;
  Preferences _memoria;  // guarda el record aunque se apague la placa

  int _estado = INICIO;
  int _vaso = PINTA;
  int _resultado = BIEN;
  float _nivel = 0;   // altura de la espuma desde el fondo del vaso
  int _tope = 0;      // altura objetivo desde el fondo del vaso
  int _puntos = 0;
  int _ganados = 0;   // puntos de la ultima ronda
  int _racha = 0;
  int _vidas = 3;
  int _cx = 130;      // centro del vaso que se esta dibujando
  int _record = 0;
  unsigned long _tiempo = 0;   // ultimo fotograma
  unsigned long _cambio = 0;   // cuando cambio de estado por ultima vez
};
