#include "nm_wifi.h"
#include "spdlog/spdlog.h"

#include <cstdlib>
#include <fcntl.h>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace nm {

static int run(std::vector<std::string> args, std::string &out) {
  out.clear();
  args.insert(args.begin(), {"env", "LC_ALL=C", "nmcli"});
  std::vector<char *> argv;
  for (auto &a : args) argv.push_back(&a[0]);
  argv.push_back(NULL);
  int p[2];
  if (pipe2(p, O_CLOEXEC) != 0) return -1;
  const pid_t pid = fork();
  if (pid == 0) {
    const int nul = open("/dev/null", O_RDONLY);
    dup2(nul, 0);
    dup2(p[1], 1);
    dup2(p[1], 2);
    execvp(argv[0], argv.data());
    _exit(127);
  }
  close(p[1]);
  char buf[1024];
  ssize_t n;
  while (pid > 0 && (n = read(p[0], buf, sizeof buf)) > 0) out.append(buf, n);
  close(p[0]);
  int st = 0;
  if (pid < 0 || waitpid(pid, &st, 0) < 0 || !WIFEXITED(st)) return -1;
  return WEXITSTATUS(st);
}

/* Una linea de `nmcli -t`: campos con ':' y "\:" dentro del texto */
static std::vector<std::string> fields(const std::string &line) {
  std::vector<std::string> f(1);
  for (size_t i = 0; i < line.size(); i++) {
    if (line[i] == '\\' && i + 1 < line.size()) f.back() += line[++i];
    else if (line[i] == ':') f.emplace_back();
    else f.back() += line[i];
  }
  return f;
}

static std::vector<std::vector<std::string>> table(const std::string &out, size_t cols) {
  std::vector<std::vector<std::string>> t;
  std::istringstream in(out);
  std::string line;
  while (std::getline(in, line)) {
    auto f = fields(line);
    if (f.size() == cols) t.push_back(f);
  }
  return t;
}

std::string device() {
  std::string out;
  if (run({"-t", "-f", "DEVICE,TYPE,STATE", "device"}, out) != 0) return "";
  for (auto &f : table(out, 3))
    if (f[1] == "wifi" && f[2] != "unmanaged") return f[0];
  return "";
}

std::vector<Net> scan(const std::string &dev, bool rescan) {
  std::vector<std::string> cmd = {"-t", "-f", "IN-USE,SIGNAL,SECURITY,SSID", "device", "wifi", "list", "ifname", dev};
  std::string out;
  auto with = cmd;
  with.insert(with.end(), {"--rescan", rescan ? "yes" : "no"});
  if (run(with, out) != 0) {   // nmcli antiguo, sin --rescan
    if (rescan) {
      run({"device", "wifi", "rescan", "ifname", dev}, out);
      sleep(4);
    }
    if (run(cmd, out) != 0) spdlog::warn("nmcli scan: {}", out);
  }
  std::map<std::string, Net> best;   // un punto de acceso por red: el mas fuerte
  for (auto &f : table(out, 4)) {
    if (f[3].empty()) continue;
    const Net n{f[3], atoi(f[1].c_str()), !f[2].empty() && f[2] != "--", f[0] == "*"};
    auto it = best.find(n.ssid);
    if (it == best.end()) { best[n.ssid] = n; continue; }
    const bool used = it->second.in_use || n.in_use;
    if (n.signal > it->second.signal) it->second = n;
    it->second.in_use = used;
  }
  std::vector<Net> v;
  for (auto &b : best) v.push_back(b.second);
  return v;
}

static std::vector<std::pair<std::string, std::string>> profiles() {   // ssid, uuid
  std::vector<std::pair<std::string, std::string>> v;
  std::string out, ssid;
  run({"-t", "-f", "UUID,TYPE", "connection", "show"}, out);
  for (auto &f : table(out, 2)) {
    if (f[1] != "802-11-wireless" && f[1] != "wifi") continue;
    if (run({"-t", "-f", "802-11-wireless.ssid", "connection", "show", "uuid", f[0]}, ssid) != 0) continue;
    for (auto &s : table(ssid, 2)) v.push_back({s[1], f[0]});
  }
  return v;
}

std::map<std::string, std::string> saved() {
  std::map<std::string, std::string> m;
  for (auto &p : profiles()) m.insert(p);
  return m;
}

static std::string reason(const std::string &out) {
  std::istringstream in(out);
  std::string line, last = "NetworkManager did not answer";
  while (std::getline(in, line)) if (line.rfind("Error", 0) == 0) last = line;
  return last;
}

std::string connect(const std::string &dev, const std::string &ssid, const std::string &password,
                    const std::string &uuid, bool &bad_password) {
  bad_password = false;
  std::string out;
  int rc;
  if (!uuid.empty()) {
    if (!password.empty() && run({"connection", "modify", "uuid", uuid, "802-11-wireless-security.psk", password}, out) != 0)
      return reason(out);
    rc = run({"-w", "45", "connection", "up", "uuid", uuid, "ifname", dev}, out);
  } else {
    const auto before = profiles();
    std::vector<std::string> cmd = {"-w", "45", "device", "wifi", "connect", ssid, "ifname", dev};
    if (!password.empty()) cmd.insert(cmd.end(), {"password", password});
    rc = run(cmd, out);
    if (rc != 0) {   // que no quede guardado un intento fallido
      std::string o;
      for (auto &p : profiles()) {
        bool old = false;
        for (auto &b : before) old = old || b.second == p.second;
        if (!old && p.first == ssid) run({"connection", "delete", "uuid", p.second}, o);
      }
    }
  }
  if (rc == 0) return "";
  const std::string r = reason(out);
  bad_password = out.find("ecrets were required") != std::string::npos || out.find("psk") != std::string::npos;
  spdlog::warn("nmcli connect: {}", r);
  return r;
}

std::string forget(const std::string &ssid) {
  std::string out, err;
  bool any = false;
  for (auto &p : profiles()) {
    if (p.first != ssid) continue;
    any = true;
    if (run({"connection", "delete", "uuid", p.second}, out) != 0) err = reason(out);
  }
  return any ? err : "This network is not saved";
}

}  // namespace nm
