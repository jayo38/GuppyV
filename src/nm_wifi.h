#ifndef __NM_WIFI_H__
#define __NM_WIFI_H__

#include <map>
#include <string>
#include <vector>

/* WiFi con NetworkManager (MainsailOS, Raspberry Pi OS, CB1...). Alli manda el:
 * lo que se cambie directamente en wpa_supplicant lo deshace. Todo por nmcli y
 * sin shell; salvo device(), las llamadas tardan segundos: nunca en el hilo de LVGL. */
namespace nm {

struct Net { std::string ssid; int signal; bool secured; bool in_use; };

std::string device();                                   // "" = la WiFi no la lleva NetworkManager
std::vector<Net> scan(const std::string &dev, bool rescan);
std::map<std::string, std::string> saved();             // ssid -> uuid
// uuid vacio = red nueva. Devuelve "" si conecta, o el motivo.
std::string connect(const std::string &dev, const std::string &ssid, const std::string &password,
                    const std::string &uuid, bool &bad_password);
std::string forget(const std::string &ssid);            // borra todos los perfiles de esa red

}  // namespace nm

#endif // __NM_WIFI_H__
