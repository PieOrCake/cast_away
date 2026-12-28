#pragma once
#include <string>

// Small blocking HTTPS GET helper shared by all background workers. Every
// request can be aborted, so unloading the addon never waits on the network.
namespace Http {

struct Response {
    int         status = 0;   // HTTP status code; 0 = network failure or cancelled
    std::string body;
    bool Ok() const { return (status == 200 || status == 206) && !body.empty(); }
};

void     Init();              // allow requests (call on addon load)
void     Shutdown();          // abort active requests and refuse new ones
bool     IsStopped();         // true once Shutdown() has been called
Response Get(const std::string& url);

} // namespace Http
