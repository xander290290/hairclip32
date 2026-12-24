// Cara animada con varias expresiones que flota arriba y abajo,
// con parpadeo y mirar a los lados (sola de vez en cuando o al pedirlo).
// Pensada para una pantalla de 320x170.
// Dibuja en el lienzo que se le pase; enviarlo a la pantalla es cosa de quien lo usa.
#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>

// En un lienzo con paleta (GFXcanvas8) son posiciones de la paleta;
// en uno normal, colores RGB565
struct CaraColores {
  uint16_t fondo, cara;
  uint16_t lagrima;  // triste
  uint16_t nauseas;  // angustiado, con ganas de vomitar
};

class Cara {
public:
  // En el orden en que van pasando con siguienteExpresion()
  // CONTADOR muestra a su derecha el numero de logins incorrectos
  enum Expresion { SONRIENTE, ENFADADO, TRISTE, ANGUSTIADO, MAREADO,
                   PENSANDO, DURMIENDO, CON_SUENO, CONTADOR, TOTAL_EXPRESIONES };

  // mostrar: funcion que pinta y envia un fotograma; los gestos la llaman
  // en cada paso de la animacion (suele llamar a su vez a dibujar())
  Cara(Adafruit_GFX& lienzo, const CaraColores& colores, void (*mostrar)());

  void dibujar();  // pinta la cara en el lienzo

  void siguienteExpresion();  // despues de la ultima vuelve a sonriente
  void ponerExpresion(Expresion e) { _expresion = e; }
  Expresion expresion() const { return _expresion; }

  // Contador de logins incorrectos
  void ponerContador(int n) { _contador = n; }
  // Avisa: durante unos segundos muestra la cara de aviso con el numero n
  void avisar(int n);
  bool avisando() const { return millis() < _avisoHasta; }

  // Gestos: no vuelven hasta que acaba la animacion
  void parpadear();  // solo si la expresion tiene los ojos abiertos
  void mirarALosLados();

  bool haciendoGesto() const { return _haciendoGesto; }

private:
  void esperar(unsigned long ms);
  int miradaSola();  // desplazamiento de la mirada automatica en este momento

  // Encoger y flotar: pasan medidas de la cara a la pantalla
  int X(int x) const;
  int Y(int y) const;
  int L(int largo) const;
  void circulo(int x, int y, int r, uint16_t color);
  void rect(int x, int y, int w, int h, uint16_t color);
  void rectRedondo(int x, int y, int w, int h, int r, uint16_t color);
  void triangulo(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color);

  // Piezas
  void dibujarOjo(int x, int y, int alto);
  void trazo(int x0, int y0, int x1, int y1, int grosor, uint16_t color);
  void arco(int x, int y, int ancho, int subida, int grosor, uint16_t color);
  void onda(int x, int y, int ancho, int altura, float paso, float fase, int grosor, uint16_t color);
  void espiral(int x, int y, float giro);

  // Expresiones: reciben el centro de cada ojo y de la boca
  void dibujarSonriente(int izq, int der, int boca);
  void dibujarEnfadado(int izq, int der, int boca);
  void dibujarTriste(int izq, int der, int boca);
  void dibujarAngustiado(int izq, int der, int boca);
  void dibujarMareado(int izq, int der, int boca);
  void dibujarPensando(int izq, int der, int boca);
  void dibujarDurmiendo(int izq, int der, int boca);
  void dibujarConSueno(int izq, int der, int boca);
  void dibujarAviso(int izq, int der, int boca);  // cara de aviso
  void dibujarNumero(int n);                       // numero a la derecha de la cara

  Adafruit_GFX& _lienzo;
  CaraColores _c;
  void (*_mostrar)();

  Expresion _expresion = SONRIENTE;
  int _altoOjos;     // altura actual de los ojos (baja al parpadear)
  int _mirada = 0;   // desplazamiento de la cara: negativo = izquierda
  int _flotar = 0;   // desplazamiento vertical del flotar en este fotograma
  int _ladoSolo = 0;  // mirada automatica: 1 derecha, -1 izquierda, 0 no esta mirando
  unsigned long _inicioSolo = 0;      // cuando empezo a mirar
  unsigned long _proximaSola = 3000;  // cuando toca la siguiente vez
  bool _haciendoGesto = false;

  int _contador = 0;            // logins incorrectos que se muestran
  int _contadorAviso = 0;       // numero que se muestra durante el aviso
  unsigned long _avisoHasta = 0;  // hasta cuando dura el aviso
};
