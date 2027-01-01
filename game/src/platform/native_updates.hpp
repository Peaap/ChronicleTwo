#pragma once
#include <string>
#include <vector>

namespace dc2::updates {
struct Status {
    std::string phase, channel, current, message, version, previous, digest, installed;
    std::vector<std::string> notes;
    double mib = 0;
    bool Busy() const { return phase == "checking" || phase == "transfer"; }
    bool Ready() const { return phase == "ready" || phase == "rollback"; }
    bool Available() const { return Ready() || (phase == "offer" && version != current); }
};
const Status &Get();
bool Packaged();
bool Configure(int argc, const char **argv);
void Start();
void Pump();
void Check();
void NextChannel();
void Download();
void Restore();
void Cancel();
bool Request();
void Undo();
void Finish(bool cleanQuit);
}
