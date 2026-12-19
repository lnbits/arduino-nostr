// Exercise the ESP32 transport on a desktop with the system Mbed TLS library.
#include "detail/Platform.h"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>

using namespace Nostr::detail;

static int dialTest(Transport &io, unsigned slot, Endpoint &server, const char *pem) {
    const auto start = io.millis();
    int result;
    do {
        result = io.connect(slot, server, pem);
        if (!result)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        assert(io.millis() - start < 5000);
    } while (!result);
    io.close(slot);
    return result;
}

int main(int argc, char **argv) {
    assert(argc == 3);
    std::ifstream ca(argv[1]);
    std::string pem((std::istreambuf_iterator<char>(ca)), {});
    assert(!pem.empty());
    Endpoint server;
    server.port = std::atoi(argv[2]);
    std::unique_ptr<Transport> io(platform());
    strcpy(server.host, "localhost");
    assert(dialTest(*io, 0, server, "invalid PEM") < 0);
    for (unsigned round = 0; round < 12; ++round) {
        const unsigned i = round % 3;
        // Interrupt a connection before it has finished handshaking.
        assert(io->connect(i, server, pem.c_str()) == 0);
        io->close(i);
        assert(dialTest(*io, i, server, pem.c_str()) == 1);
        strcpy(server.host, "127.0.0.1");
        assert(dialTest(*io, i, server, pem.c_str()) < 0);
        strcpy(server.host, "localhost");
        assert(dialTest(*io, i, server, pem.c_str()) == 1);
        if (i == 2)
            io->release(i);
    }
}
