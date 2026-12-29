// The connection between the PCs of an online game: one hosts, the others join it. This file only moves
// messages. What they mean is in online.cpp.
#pragma once
#include <string>
#include <vector>

const int NET_PORT = 27115;  // TCP for the game, UDP for finding it on the same network
const int NET_MAX = 8;       // players, the host included

bool netHost(std::string &err);
bool netJoin(const std::string &address, std::string &err);  // begins to connect
void netClose();
enum NetState { NET_OFF, NET_CONNECTING, NET_UP };
NetState netState();
void netPoll(double now);  // receives and sends what is waiting
struct NetEvent {
    enum Kind { JOINED, LEFT, MESSAGE } kind;  // somebody connected, left, or said something
    int who;                              // for the host 1 to 7, for the others always 0, the host
    std::string data;
};
bool netNext(NetEvent &e);
void netSend(int who, const std::string &data, bool canSkip = false);  // canSkip: not worth sending late
void netKick(int who);  // after what is still waiting for them has been sent
std::vector<std::string> netAddresses();  // of this PC, to tell friends

struct NetGame {  // a game that somebody hosts on this network
    std::string address, name;
    double seen;
};
void netAnnounce(const std::string &name);  // the host, every second or two
void netListen(bool on);                    // while the menu is open
const std::vector<NetGame> &netGames(double now);
