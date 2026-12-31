#ifdef ARDUINO
#include "port.h"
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
      k = PortClient();  // the rest of it must not run either
      return;
    }
    std::string answer;
    if (k.tooLong) k.scpi->error(SCPI_ERROR_INPUT_BUFFER_OVERRUN, "a line has 400 characters at most");
    else answer = k.scpi->run(k.line);
    k.line.clear();
    k.tooLong = false;
    if (k.tcp.status() != ESTABLISHED) return;  // it has left without waiting. What it sent before, perhaps an OUTP OFF, still counts
    if (int(answer.size()) > k.tcp.availableForWrite()) {  // it doesn't read its answers
      k.tcp.abort();
      k = PortClient();
    } else if (!answer.empty()) k.tcp.write(answer.data(), answer.size());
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
      for (PortClient &k : clients) k = PortClient();
    }
  }
  if (!open) return;
  if (server.hasClient()) {
    WiFiClient fresh = server.accept();
    PortClient *free = nullptr;
    for (PortClient &k : clients)
      if (!k.scpi) free = &k;
    if (free) {
      *free = PortClient();
      free->tcp = fresh;
      // Notice clients that have silently gone. The library crashes here with one that has already left.
      if (free->tcp.status() == ESTABLISHED) free->tcp.keepAlive(15, 5, 3);
      free->scpi.reset(new Scpi(supply, control, storeSaved));
    } else fresh.abort();
  }
  for (PortClient &k : clients) {
    if (k.scpi) serve(k);
    if (k.scpi && !k.tcp.connected() && !k.tcp.available()) k = PortClient();  // gone, and all it sent is done: gives its memory back
    if (k.scpi) control.usedAt = stamp();
  }
}
#endif
