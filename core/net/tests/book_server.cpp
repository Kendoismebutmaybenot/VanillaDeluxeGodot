// A made-up address book on this PC (fake_book.h) for whole programs: 40 places on ports from PORT on. Nothing leaves the PC.
//   book_server PORT SECONDS
#include <stdio.h>
#include <stdlib.h>
#include <memory>
#include <algorithm>
#include "fake_book.h"
#include "../secure.h"

using namespace net;

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    setvbuf(stdout, nullptr, _IONBF, 0);
    const int port = atoi(argv[1]);
    FakeBook book(40);
    std::vector<std::unique_ptr<Udp>> socket;
    for (size_t i = 0; i < book.node.size(); i++) {
        socket.push_back(std::make_unique<Udp>());
        if (!socket[i]->open((uint16_t) (port + (int) i), true)) return printf("port %d is taken\n", port + (int) i), 1;
        Address::parse(("127.0.0.1:" + std::to_string(port + (int) i)).c_str(), &book.node[i].at);
    }
    std::vector<Address> client;                  // whoever has asked something
    const Micros end = now_us() + (Micros) (atof(argv[2]) * 1e6);
    while (now_us() < end) {
        book.now = now_us();
        for (size_t i = 0; i < socket.size(); i++) {
            uint8_t d[2048];
            Address from;
            while (const int n = socket[i]->receive(&from, d, sizeof d)) {
                const size_t c = (size_t) (std::find(client.begin(), client.end(), from) - client.begin());
                if (c == client.size()) client.push_back(from), book.add();
                book.question((int) c, book.node[i].at, std::string((const char *) d, (size_t) n));
            }
        }
        book.step(now_us());
        for (size_t c = 0; c < client.size(); c++)
            for (auto &in = book.client[c].in; !in.empty(); in.pop_front())
                for (size_t i = 0; i < socket.size(); i++) if (book.node[i].at == in.front().first) socket[i]->send(client[c], in.front().second.data(), (int) in.front().second.size());
        socket[0]->wait(2);
    }
    printf("%d questions, %d notes kept, %d refused, %d programs\n", book.questions, book.kept, book.refused, (int) client.size());
}
