// Which requests are carried out, and in which order. No Arduino here, so that it can be tested.
//
// Who gets a place when many ask at once. Every request takes 3 to 4 KB, and a board without memory restarts, which ends the output.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <utility>
#include <vector>

enum Ask { ASK_LONG, ASK_SHORT, ASK_OFF };

// Short: commands, and the state that an open page asks for. Long: the page, the history, a log.
// longs and all: requests under way
inline bool admitted(Ask ask, long longs, long all, uint32_t heap) {
  if (ask == ASK_OFF) return true;
  return heap >= 6000 && all < 3 && (ask != ASK_LONG || longs < 2);  // one place is left for the short ones while a chart or log loads
}

// What waits for the main loop.
template <class Job> class Queue {
 public:
  static const size_t MOST = 8;
  // Whether another job fits. Off goes first, and nothing asked before it may still happen after it: those jobs are given to cancel.
  template <class Cancel> bool room(bool off, Cancel cancel) {
    if (off) {
      for (Job &job : jobs) cancel(job);
      jobs.clear();
    }
    return jobs.size() < MOST;
  }
  void add(Job job) { jobs.push_back(std::move(job)); }
  bool empty() const { return jobs.empty(); }
  Job take() {
    Job job = std::move(jobs.front());
    jobs.erase(jobs.begin());
    return job;
  }

 private:
  std::vector<Job> jobs;
};

// The network can hold a request back and deliver it after later ones. So On comes with the uptime of the board that the page has seen
// last, in ms, and is refused when that is old, or from before the last request to switch off.
class Presses {
 public:
  void off(uint32_t now) { any = true, offAt = now; }
  bool fresh(uint32_t seen, uint32_t now) const {
    const uint32_t age = now - seen;  // huge if it is from before a restart
    return age <= 5000 && !(any && now - offAt <= age);
  }

 private:
  bool any = false;
  uint32_t offAt = 0;
};
