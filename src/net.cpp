#include "net.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Sock;
static const Sock NONE = INVALID_SOCKET;
static bool waits() { return WSAGetLastError() == WSAEWOULDBLOCK; }
static void shut(Sock s) { closesocket(s); }
static const int QUIET = 0;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
static const Sock NONE = -1;
static bool waits() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static void shut(Sock s) { close(s); }
#ifdef MSG_NOSIGNAL
static const int QUIET = MSG_NOSIGNAL;
#else
static const int QUIET = 0;
#endif
#endif
#include <algorithm>
#include <cstring>
#include <deque>

struct Link {
    Sock s;
    std::string in, out;
    double heard, leaving;  // when something came last, and until when a parting message may still go out
    bool known;             // the game has been told about it
    Link() : s(NONE), heard(0), leaving(0), known(false) {}
};
static Link links[NET_MAX];
static Sock door = NONE, ear = NONE;
static NetState state = NET_OFF;
static bool hosting = false;
static double since = 0, clockNow = 0;
static std::deque<NetEvent> events;
static std::vector<NetGame> games;
static const size_t BIGGEST = 60000, TOO_MUCH = 3000000;
static const char HELLO[] = "PORTCALDER1 ";

static void startUp() {
#ifdef _WIN32
    static bool done = false;
    WSADATA d;
    if (!done) done = WSAStartup(MAKEWORD(2, 2), &d) == 0;
#endif
}
static void dontWait(Sock s) {
#ifdef _WIN32
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
}
static void setUp(Sock s) {
    int on = 1;
    dontWait(s);
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on);
#ifdef SO_NOSIGPIPE
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, (const char *)&on, sizeof on);
#endif
}
static void tell(NetEvent::Kind k, int who, const std::string &d = "") {
    NetEvent e = {k, who, d};
    events.push_back(e);
}
static void drop(int i) {
    Link &l = links[i];
    if (l.s != NONE) shut(l.s);
    bool known = l.known;
    l = Link();
    if (known || !hosting) tell(NetEvent::LEFT, i);
    if (!hosting) state = NET_OFF;
}
bool netHost(std::string &err) {
    netClose();
    startUp();
    door = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a;
    std::memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(NET_PORT);
#ifndef _WIN32
    int on = 1;
    setsockopt(door, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof on);
#endif
    if (door == NONE || bind(door, (sockaddr *)&a, sizeof a) || listen(door, 8)) {
        if (door != NONE) shut(door);
        door = NONE;
        err = "This PC already hosts a game";
        return false;
    }
    dontWait(door);
    hosting = true;
    state = NET_UP;
    return true;
}
bool netJoin(const std::string &address, std::string &err) {
    netClose();
    startUp();
    addrinfo want, *got = 0;
    std::memset(&want, 0, sizeof want);
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_STREAM;
    if (address.empty() || getaddrinfo(address.c_str(), 0, &want, &got) || !got) {
        err = "That address doesn't exist";
        return false;
    }
    sockaddr_in a = *(sockaddr_in *)got->ai_addr;
    freeaddrinfo(got);
    a.sin_port = htons(NET_PORT);
    Sock s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == NONE) {
        err = "This PC has no network";
        return false;
    }
    setUp(s);
    connect(s, (sockaddr *)&a, sizeof a);  // goes on in netPoll
    links[0] = Link();
    links[0].s = s;
    hosting = false;
    state = NET_CONNECTING;
    since = 0;
    return true;
}
static bool push(Link &l) {  // false when the line is dead
    while (!l.out.empty()) {
        int n = (int)send(l.s, l.out.data(), (int)std::min(l.out.size(), (size_t)65536), QUIET);
        if (n < 0) return waits();
        if (!n) return true;
        l.out.erase(0, n);
    }
    return true;
}
void netClose() {
    for (Link &l : links) {
        if (l.s != NONE) push(l), shut(l.s);
        l = Link();
    }
    if (door != NONE) shut(door);
    door = NONE;
    events.clear();
    hosting = false;
    state = NET_OFF;
}
NetState netState() { return state; }
static bool pull(int i) {
    Link &l = links[i];
    char b[16384];
    for (int k = 0; k < 40; k++) {
        int n = (int)recv(l.s, b, sizeof b, 0);
        if (n == 0) return false;
        if (n < 0) {
            if (waits()) break;
            return false;
        }
        l.in.append(b, n);
        l.heard = clockNow;
    }
    size_t at = 0;
    while (l.in.size() - at >= 2) {
        size_t n = (unsigned char)l.in[at] | (size_t)(unsigned char)l.in[at + 1] << 8;
        if (!n || n > BIGGEST) return false;  // not this game
        if (l.in.size() - at < n + 2) break;
        tell(NetEvent::MESSAGE, i, l.in.substr(at + 2, n));
        at += n + 2;
    }
    l.in.erase(0, at);
    return true;
}
static void hearGames();
void netPoll(double now) {
    clockNow = now;
    hearGames();
    if (state == NET_CONNECTING) {
        Sock s = links[0].s;
        if (!since) since = now;
        fd_set w, x;
        FD_ZERO(&w);
        FD_ZERO(&x);
        FD_SET(s, &w);
        FD_SET(s, &x);
        timeval t = {0, 0};
        int n = select((int)s + 1, 0, &w, &x, &t), e = 0;
        socklen_t len = sizeof e;
        if (n > 0) getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&e, &len);
        if ((n > 0 && (e || FD_ISSET(s, &x))) || now - since > 10) {
            drop(0);
            return;
        }
        if (n <= 0) return;
        state = NET_UP;
        links[0].heard = now;
        links[0].known = true;
        tell(NetEvent::JOINED, 0);
    }
    if (door != NONE)
        for (;;) {
            Sock s = accept(door, 0, 0);
            if (s == NONE) break;
            int i = 1;
            while (i < NET_MAX && links[i].s != NONE) i++;
            if (i == NET_MAX) {
                shut(s);
                continue;
            }
            setUp(s);
            links[i] = Link();
            links[i].s = s;
            links[i].heard = now;
            links[i].known = true;
            tell(NetEvent::JOINED, i);
        }
    for (int i = 0; i < NET_MAX; i++) {
        Link &l = links[i];
        if (l.s == NONE) continue;
        bool ok = push(l);
        if (l.leaving > 0) {
            if (!ok || l.out.empty() || now > l.leaving) drop(i);
            continue;
        }
        if (!ok || !pull(i) || now - l.heard > 40 || l.out.size() > TOO_MUCH) drop(i);  // loading a big map takes a while
    }
}
bool netNext(NetEvent &e) {
    if (events.empty()) return false;
    e = events.front();
    events.pop_front();
    return true;
}
void netSend(int who, const std::string &data, bool canSkip) {
    if (who < 0 || who >= NET_MAX || data.empty() || data.size() > BIGGEST) return;
    Link &l = links[who];
    if (l.s == NONE || state != NET_UP || l.leaving > 0 || (canSkip && l.out.size() > 40000)) return;
    l.out += (char)(data.size() & 255);
    l.out += (char)(data.size() >> 8);
    l.out += data;
}
void netKick(int who) {
    if (who >= 0 && who < NET_MAX && links[who].s != NONE) links[who].leaving = clockNow + 2;
}
static std::vector<in_addr> ownAddresses() {
    std::vector<in_addr> r;
#ifdef _WIN32
    startUp();
    char name[256] = "";
    addrinfo want, *got = 0;
    std::memset(&want, 0, sizeof want);
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_STREAM;
    if (gethostname(name, sizeof name) || getaddrinfo(name, 0, &want, &got)) return r;
    for (addrinfo *a = got; a; a = a->ai_next) r.push_back(((sockaddr_in *)a->ai_addr)->sin_addr);
    freeaddrinfo(got);
#else
    ifaddrs *all = 0;
    if (getifaddrs(&all)) return r;
    for (ifaddrs *a = all; a; a = a->ifa_next)
        if (a->ifa_addr && a->ifa_addr->sa_family == AF_INET && ntohl(((sockaddr_in *)a->ifa_addr)->sin_addr.s_addr) >> 24 != 127)
            r.push_back(((sockaddr_in *)a->ifa_addr)->sin_addr);
    freeifaddrs(all);
#endif
    return r;
}
std::vector<std::string> netAddresses() {
    std::vector<std::string> r;
    for (in_addr a : ownAddresses()) r.push_back(inet_ntoa(a));
    return r;
}
void netAnnounce(const std::string &name) {
    std::string s = HELLO + name;
    for (in_addr from : ownAddresses()) {  // once through every network card, VPNs included
        Sock u = socket(AF_INET, SOCK_DGRAM, 0);
        if (u == NONE) return;
        int on = 1;
        setsockopt(u, SOL_SOCKET, SO_BROADCAST, (const char *)&on, sizeof on);
        dontWait(u);
        sockaddr_in a;
        std::memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_addr = from;
        if (!bind(u, (sockaddr *)&a, sizeof a)) {
            a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
            a.sin_port = htons(NET_PORT);
            sendto(u, s.data(), (int)s.size(), QUIET, (sockaddr *)&a, sizeof a);
        }
        shut(u);
    }
}
void netListen(bool on) {
    if (on == (ear != NONE)) return;
    if (!on) {
        shut(ear);
        ear = NONE;
        return;
    }
    startUp();
    games.clear();
    ear = socket(AF_INET, SOCK_DGRAM, 0);
    if (ear == NONE) return;
    int yes = 1;
    setsockopt(ear, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof yes);
    dontWait(ear);
    sockaddr_in a;
    std::memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(NET_PORT);
    if (bind(ear, (sockaddr *)&a, sizeof a)) {
        shut(ear);
        ear = NONE;
    }
}
static void hearGames() {
    if (ear == NONE) return;
    char b[256];
    for (int k = 0; k < 20; k++) {
        sockaddr_in a;
        socklen_t len = sizeof a;
        int n = (int)recvfrom(ear, b, sizeof b, 0, (sockaddr *)&a, &len);
        size_t head = sizeof HELLO - 1;
        if (n < 0) break;
        if ((size_t)n <= head || std::memcmp(b, HELLO, head)) continue;
        NetGame g;
        g.address = inet_ntoa(a.sin_addr);
        for (size_t i = head; i < (size_t)n && g.name.size() < 40; i++)
            if (b[i] >= 32 && b[i] < 127) g.name += b[i];
        g.seen = clockNow;
        bool old = false;
        for (NetGame &o : games)
            if (o.address == g.address) o = g, old = true;
        if (!old && games.size() < 6) games.push_back(g);
    }
}
const std::vector<NetGame> &netGames(double now) {
    for (size_t i = 0; i < games.size();)
        if (now - games[i].seen > 6)
            games.erase(games.begin() + i);
        else
            i++;
    return games;
}
