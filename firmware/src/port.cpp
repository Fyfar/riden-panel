#ifdef ARDUINO
#include "port.h"
#include "network.h"
#include <ESP8266WiFi.h>
#include "storage.h"

// Two clients at most, each with its own error queue. Nothing here waits for a client.
struct PortClient {
  WiFiClient tcp;
  std::string line;
  bool tooLong = false;
  std::unique_ptr<Scpi> scpi;
};
static WiFiServer server(SCPI_PORT);
static PortClient clients[2];

static void serve(PortClient &k) {
  while (k.tcp.available()) {
    char ch = k.tcp.read();
    if (ch != '\n') {
      if (k.line.size() < 400) k.line += ch;
      else k.tooLong = true;
      continue;
    }
    // A web page can make a browser post commands here. Its first line is "POST /..."; no SCPI command has " /".
    if (k.line.find(" /") != std::string::npos) {
      k.tcp.abort();
      k.scpi.reset();
      return;
    }
    std::string answer;
    if (k.tooLong) k.scpi->error(SCPI_ERROR_INPUT_BUFFER_OVERRUN, "a line has 400 characters at most");
    else answer = k.scpi->run(k.line);
    k.line.clear();
    k.tooLong = false;
    if (int(answer.size()) > k.tcp.availableForWrite()) k.tcp.abort();  // it doesn't read its answers
    else if (!answer.empty()) k.tcp.write(answer.data(), answer.size());
    return;  // one line per pass, so the safety rules get their turn in between
  }
}

void portLoop(Supply &supply, Control &control) {
  static bool open;
  if (open != control.saved.scpiPort) {
    open = !open;
    if (open) server.begin(), server.setNoDelay(true);
    else {
      server.stop();
      for (PortClient &k : clients) k.tcp.stop(0), k.scpi.reset();
    }
  }
  if (!open) return;
  if (server.hasClient()) {
    WiFiClient fresh = server.accept();
    PortClient *free = nullptr;
    for (PortClient &k : clients)
      if (!k.tcp.connected()) free = &k;
    if (setupUnguarded() || fromSetup(fresh.localIP(), fresh.remoteIP())) fresh.abort();  // not over the setup network
    else if (free) {
      free->tcp = fresh;
      free->tcp.keepAlive(15, 5, 3);  // notice clients that have silently gone
      free->line.clear();
      free->tooLong = false;
      free->scpi.reset(new Scpi(supply, control, storeSaved));
    } else fresh.abort();
  }
  for (PortClient &k : clients)
    if (k.scpi) serve(k);
}
#endif
