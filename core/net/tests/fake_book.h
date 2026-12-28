// A made-up address book for tests: some dozens of places that keep notes as BEP 5 and 44 say, with the faults of the real one: places
// that are gone, that keep nothing, slow answers and lost packets. Time is made up, too.
#pragma once
#include <algorithm>
#include <map>
#include <queue>
#include <vector>
#include "../book.h"

namespace net {

struct FakeBook {
    struct Note { std::string v, k, sig, salt; int64_t seq = 0; };
    struct Node { uint8_t id[20]; Address at; bool dead = false, keeps = true; std::map<std::string, Note> notes; };
    struct Late { Micros at; int client; Address from; std::vector<uint8_t> data; bool operator<(const Late &o) const { return at > o.at; } };
    struct Client : Mail {
        FakeBook *book = nullptr;
        int number = 0;
        std::deque<std::pair<Address, std::vector<uint8_t>>> in;
        void send(const Address &to, const uint8_t *d, int n) override { book->question(number, to, std::string((const char *) d, (size_t) n)); }
        int receive(Address *from, uint8_t *out, int room) override {
            if (in.empty()) return 0;
            const int n = std::min((int) in.front().second.size(), room);
            *from = in.front().first;
            memcpy(out, in.front().second.data(), (size_t) n);
            in.pop_front();
            return n;
        }
    };
    std::vector<Node> node;
    std::deque<Client> client;
    std::priority_queue<Late> late;
    Micros now = 1000000;
    double loss = 0.03, wait_ms = 60;
    Random random{7};
    int refused = 0, kept = 0, questions = 0;

    explicit FakeBook(int nodes, double dead = 0.15, double stingy = 0.1) {
        for (int i = 0; i < nodes; i++) {
            Node n;
            for (auto &b : n.id) b = (uint8_t) random.next();
            n.at.ip[10] = n.at.ip[11] = 0xff;
            n.at.ip[12] = 50, n.at.ip[13] = (uint8_t) (i >> 8), n.at.ip[14] = (uint8_t) i, n.at.ip[15] = 1, n.at.port = 6881;
            n.dead = i > 2 && random.unit() < dead;
            n.keeps = random.unit() >= stingy;
            node.push_back(n);
        }
    }
    Client &add() {
        client.emplace_back();
        client.back().book = this, client.back().number = (int) client.size() - 1;
        return client.back();
    }
    void step(Micros to) {
        now = to;
        while (!late.empty() && late.top().at <= now) {
            client[(size_t) late.top().client].in.push_back({late.top().from, late.top().data});
            late.pop();
        }
    }

    // ---- a small reader for what our own client writes: enough for tests
    static std::string word(const std::string &d, const std::string &name) {
        const size_t at = d.find(std::to_string(name.size()) + ":" + name);
        if (at == std::string::npos) return "";
        const size_t p = at + std::to_string(name.size()).size() + 1 + name.size();
        const size_t n = (size_t) atoi(d.c_str() + p), c = d.find(':', p);
        return d.substr(c + 1, n);
    }
    static std::string text(const std::string &s) { return std::to_string(s.size()) + ":" + s; }
    std::string token(const Node &n, int from) const { return std::string((const char *) n.id, 4) + std::to_string(from); }
    void answer(int to, const Node &n, const std::string &d) {
        if (random.unit() < loss) return;
        Late l;
        l.at = now + (Micros) (wait_ms * 1000 * (0.5 + 2.5 * random.unit() * random.unit()));
        l.client = to, l.from = n.at, l.data.assign(d.begin(), d.end());
        late.push(l);
    }
    std::string nearest(const std::string &target) {
        std::vector<std::pair<std::string, const Node *>> all;
        for (auto &n : node) {
            std::string away(20, 0);
            for (int k = 0; k < 20; k++) away[(size_t) k] = (char) (n.id[k] ^ (uint8_t) target[(size_t) k]);
            all.push_back({away, &n});
        }
        std::sort(all.begin(), all.end());
        std::string out;
        for (size_t i = 0, n = 0; i < all.size() && n < 8; i++) {
            if (random.unit() < 0.2) continue;               // nobody knows them all
            out += std::string((const char *) all[i].second->id, 20) + std::string((const char *) all[i].second->at.ip + 12, 4) + (char) (all[i].second->at.port >> 8) + (char) all[i].second->at.port;
            n++;
        }
        return out;
    }
    void question(int from, const Address &to, const std::string &d) {
        questions++;
        if (random.unit() < loss) return;
        for (auto &n : node) {
            if (!(n.at == to) || n.dead) continue;
            const std::string id = text(std::string((const char *) n.id, 20)), tail = "1:t" + text(d.substr(d.rfind("1:t2:") + 5, 2)) + "1:y1:re";
            const std::string target = word(d, "target");
            const auto no = [&](const std::string &why) { refused++; answer(from, n, "d1:eli" + why + "e4:nonee" + "1:t" + text(d.substr(d.rfind("1:t2:") + 5, 2)) + "1:y1:ee"); };
            if (d.find("1:q9:find_node") != std::string::npos) return answer(from, n, "d1:rd2:id" + id + "5:nodes" + text(nearest(target)) + "e" + tail);
            if (!n.keeps) return no("204");
            if (d.find("1:q3:get") != std::string::npos) {
                const auto i = n.notes.find(target);
                std::string r = "d1:rd2:id" + id;
                if (i != n.notes.end()) r += "1:k" + text(i->second.k);
                r += "5:nodes" + text(nearest(target));
                if (i != n.notes.end()) r += "3:seqi" + std::to_string(i->second.seq) + "e3:sig" + text(i->second.sig);
                r += "5:token" + text(token(n, from));
                if (i != n.notes.end()) r += "1:v" + i->second.v;
                return answer(from, n, r + "e" + tail);
            }
            // put
            Note m;
            m.k = word(d, "k"), m.salt = word(d, "salt"), m.sig = word(d, "sig");
            const size_t v = d.find("1:v", d.find("5:token") + 9);
            const size_t c = d.find(':', v + 3);
            m.v = d.substr(v + 3, c - v - 3 + 1 + (size_t) atoi(d.c_str() + v + 3));
            m.seq = strtoll(d.c_str() + d.find("3:seqi") + 6, nullptr, 10);
            if (word(d, "token") != token(n, from)) return no("203");
            if (m.v.size() > 1000) return no("205");
            const std::string s = (m.salt.empty() ? "" : "4:salt" + text(m.salt)) + "3:seqi" + std::to_string(m.seq) + "e1:v" + m.v;
            if (m.k.size() != 32 || m.sig.size() != 64 || !sign_check((const uint8_t *) m.sig.data(), (const uint8_t *) m.k.data(), (const uint8_t *) s.data(), s.size())) return no("206");
            uint8_t t[20];
            const std::string both = m.k + m.salt;
            sha1(t, (const uint8_t *) both.data(), both.size());
            const std::string where((const char *) t, 20);
            const auto old = n.notes.find(where);
            if (old != n.notes.end() && (old->second.seq > m.seq || (old->second.seq == m.seq && old->second.v != m.v))) return no("302");
            n.notes[where] = m;
            kept++;
            return answer(from, n, "d1:rd2:id" + id + "e" + tail);
        }
    }
};

}  // namespace net
