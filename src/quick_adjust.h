#ifndef __QUICK_ADJUST_H__
#define __QUICK_ADJUST_H__

#include <functional>
#include <string>
#include <vector>

/* Ventana para cambiar un valor (temperatura, velocidad...) encima de la pantalla
 * actual, sin salir de ella. No se manda nada hasta pulsar "Set". */
namespace QuickAdjust {
  struct Spec {
    std::string title;
    std::string unit;          // "°C" o "%"
    std::string note;          // opcional
    uint32_t color;
    int value, min, max;
    int step, big_step;
    std::vector<int> presets;  // opcional
    std::function<void(int)> apply;
    std::string verb = "Set";  // texto del boton, delante del valor
  };
  void open(const Spec &spec);
  void close();
}

#endif
