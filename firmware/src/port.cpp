#ifdef ARDUINO
#include "port.h"
#include "board.h"
#include "storage.h"

// Two clients at most, each with its own error queue. Nothing here waits for a client.
struct PortClient {
  WiFiClient tcp;
  std::string line;
  bool tooLong = false;
  Source who;              // the address is gone with the connection
  uint32_t joinedAt = 0;
  bool noted = false;      // its joining is an event
  std::unique_ptr<Scpi> scpi;
};
static WiFiServer server(SCPI_PORT);
static PortClient clients[2];
const uint32_t LASTING_MS = 10000;  // some scripts connect anew for each command, and would fill the events with that

static void letGo(PortClient &k, Control &control) {
  if (k.noted) control.events.add(k.who, EV_LEFT);
  k = PortClient();
}

static void serve(PortClient &k, Control &control) {
  while (k.tcp.available()) {
    char ch = k.tcp.read();
    if (ch != '\n') {
      if (k.line.size() < 400) k.line += ch;
      else k.tooLong = true;
      continue;
    }
    // A web page can make a browser post commands here. Its first line is "POST /..."; no SCPI command has " /".
    if (k.line.find(" /") != std::string::npos) {
      control.events.add(k.who, EV_BROWSER);
      cutOff(k.tcp);
      k = PortClient();  // the rest of it must not run either
      return;
    }
    std::string answer;
    if (k.tooLong) {
      k.scpi->error(SCPI_ERROR_INPUT_BUFFER_OVERRUN, "a line has 400 characters at most");
      control.events.add(k.who, EV_REFUSED, SCPI_ERROR_INPUT_BUFFER_OVERRUN, 0, 0, k.line.c_str());
    } else {
      control.events.by = k.who;
      answer = k.scpi->run(k.line);
      control.events.by = Source();
    }
    k.line.clear();
    k.tooLong = false;
    if (!isThere(k.tcp)) return;  // it has left without waiting. What it sent before, perhaps an OUTP OFF, still counts
    if (!answer.empty() && !sendAll(k.tcp, answer.data(), answer.size())) {  // it doesn't read its answers
      cutOff(k.tcp);
      letGo(k, control);
    }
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
      for (PortClient &k : clients) letGo(k, control);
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
      free->who = {uint32_t(fresh.remoteIP()), BY_SCPI};
      free->joinedAt = millis();
      // Notice clients that have silently gone. The library crashes here with one that has already left.
      if (isThere(free->tcp)) noticeLoss(free->tcp);
      free->scpi.reset(new Scpi(supply, control, storeSaved));
    } else {
      control.events.add({uint32_t(fresh.remoteIP()), BY_SCPI}, EV_TURNED_AWAY);
      cutOff(fresh);
    }
  }
  for (PortClient &k : clients) {
    if (k.scpi) serve(k, control);
    if (k.scpi && !k.noted && millis() - k.joinedAt >= LASTING_MS) {
      k.noted = true;
      control.events.add(k.who, EV_JOINED);
    }
    if (k.scpi && !k.tcp.connected() && !k.tcp.available()) letGo(k, control);  // gone, and all it sent is done: gives its memory back
    if (k.scpi) control.usedAt = stamp();
  }
}
#endif
