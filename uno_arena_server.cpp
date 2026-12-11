// uno_arena_server.cpp
// Tier 2 backend of UNO Arena (C++17).
// Build: g++ -std=c++17 -O2 -Wall -pthread uno_arena_server.cpp -o uno_server
// Run:   ./uno_server 8080 http://<tier-1-ip>   (second argument = allowed CORS origin)
// Check: ./uno_server --check
// I/O threads put requests in the circular queue; one worker thread applies
// them in order and ticks every 100 ms (turn timers, bots, session expiry).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <signal.h>

#include "uno_data_structures.h"
#include "uno_binary_storage.h"
#include "uno_game_rules.h"

// types
struct Request {
    std::string method, path, query, body, token, origin;
    int status;
    std::string response;
    bool done;
    std::mutex m;
    std::condition_variable cv;
    Request() : status(200), done(false) {}
};

struct Session {
    int userId;
    u64 expiresAt;    // unix seconds
};

struct TimerEntry {
    u64 deadlineMs;
    int roomId;
    int turnNo;
};

bool timerLess(const TimerEntry& a, const TimerEntry& b) { return a.deadlineMs < b.deadlineMs; }

// globals
const std::string DATA_DIR = "data";
const int QUEUE_CAPACITY = 1024;
const int MAX_BODY = 65536;

std::string allowedOrigin = "*";
Storage store;
int settings[SETTING_COUNT + 1];

DynArray<UserRecord*> users;          // index = userId = record number in users.bin
HashTable<int>        userByName;     // username -> userId
HashTable<Session>    sessions;       // token -> session
PlayerBST             directory;      // username -> userId (alphabetical)
LeaderboardAVL        leaderboard;    // (score, userId)
FriendGraph           friendGraph;
BloomFilter           bannedBloom;
HashTable<int>        bannedExact;    // banned name -> record number in banned.bin
SkipList              timeline;       // finished games by endTime
DynArray<Room*>       rooms;
MinHeap<TimerEntry>   timers(timerLess);
CircularQueue<Request*> requestQueue(QUEUE_CAPACITY);

std::mutex queueMutex;
std::condition_variable queueCv;

int  nextRoomId = 1;
u64  eventSeq = 0;           // global sequence number for events.log
bool testMode = false;

// small helpers
std::string toLower(std::string s) {
    for (size_t i = 0; i < s.size(); i++)
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] - 'A' + 'a');
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if ((unsigned char)c < 0x20) continue;
        else out += c;
    }
    return out;
}

std::string jstr(const std::string& s) { return "\"" + jsonEscape(s) + "\""; }
std::string jnum(long long v) { return std::to_string(v); }
std::string jbool(bool b) { return b ? "true" : "false"; }

// Very small JSON reader: finds "key": value in a flat object.
std::string jsonGetString(const std::string& body, const std::string& key) {
    std::string pattern = "\"" + key + "\"";
    size_t p = body.find(pattern);
    if (p == std::string::npos) return "";
    p = body.find(':', p + pattern.size());
    if (p == std::string::npos) return "";
    p++;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\n' || body[p] == '\r')) p++;
    std::string out;
    if (p < body.size() && body[p] == '"') {
        p++;
        while (p < body.size() && body[p] != '"') {
            if (body[p] == '\\' && p + 1 < body.size()) {
                p++;
                if (body[p] == 'n') out += '\n';
                else out += body[p];
            } else {
                out += body[p];
            }
            p++;
        }
        return out;
    }
    while (p < body.size() && body[p] != ',' && body[p] != '}' && body[p] != ' ' && body[p] != '\n') out += body[p++];
    return out;
}

bool parseLong(const std::string& s, long long& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    long long v = strtoll(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0') return false;
    out = v;
    return true;
}

bool jsonGetInt(const std::string& body, const std::string& key, long long& out) {
    std::string v = jsonGetString(body, key);
    if (v == "true") { out = 1; return true; }
    if (v == "false") { out = 0; return true; }
    return parseLong(v, out);
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string urlDecode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') out += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && hexValue(s[i + 1]) >= 0 && hexValue(s[i + 2]) >= 0) {
            out += (char)(hexValue(s[i + 1]) * 16 + hexValue(s[i + 2]));
            i += 2;
        } else out += s[i];
    }
    return out;
}

std::string queryParam(const std::string& query, const std::string& key) {
    size_t start = 0;
    while (start <= query.size()) {
        size_t amp = query.find('&', start);
        if (amp == std::string::npos) amp = query.size();
        std::string part = query.substr(start, amp - start);
        size_t eq = part.find('=');
        std::string name = (eq == std::string::npos) ? part : part.substr(0, eq);
        if (urlDecode(name) == key) return eq == std::string::npos ? "" : urlDecode(part.substr(eq + 1));
        start = amp + 1;
    }
    return "";
}

void reply(Request* r, int status, const std::string& json) {
    r->status = status;
    r->response = json;
}

void replyError(Request* r, int status, const std::string& message) {
    reply(r, status, "{\"error\":" + jstr(message) + "}");
}

const char* COLOR_NAMES[5] = { "Red", "Yellow", "Green", "Blue", "Wild" };

// users and accounts
bool validUsername(const std::string& s) {
    if (s.size() < 3 || s.size() > 20) return false;
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

UserRecord* getUser(int userId) {
    if (userId < 0 || userId >= users.size()) return nullptr;
    return users.get(userId);
}

std::string userName(int userId) {
    UserRecord* u = getUser(userId);
    return u ? std::string(u->username) : std::string("?");
}

void saveUser(UserRecord* u) {
    u8 b[USER_SIZE];
    packUser(*u, b);
    store.users.writeRecord(u->userId, b);
}

void hashPassword(const u8* salt, const std::string& password, u8 out[32]) {
    u8* buf = new u8[16 + password.size()];
    memcpy(buf, salt, 16);
    if (!password.empty()) memcpy(buf + 16, password.data(), password.size());
    sha256(buf, 16 + password.size(), out);
    delete[] buf;
}

bool isBot(int userId) {
    UserRecord* u = getUser(userId);
    return u && (u->flags & FLAG_BOT);
}

// Adds the account to users.bin and to every in-memory structure.
UserRecord* createUser(const std::string& name, const std::string& password, u8 flags) {
    UserRecord* u = new UserRecord;
    memset(u, 0, sizeof(UserRecord));
    u->userId = (u32)users.size();
    strncpy(u->username, name.c_str(), 23);
    randomBytes(u->salt, 16);
    hashPassword(u->salt, password, u->passHash);
    u->createdAt = nowSec();
    u->flags = flags;

    u8 b[USER_SIZE];
    packUser(*u, b);
    store.users.appendRecord(b);

    users.pushBack(u);
    userByName.put(name, (int)u->userId);
    directory.insert(name, (int)u->userId);
    if (!(flags & FLAG_BOT)) leaderboard.insert(0, (int)u->userId);
    friendGraph.ensureUser((int)u->userId);
    return u;
}

// Session token -> user. nullptr if missing, expired or banned.
UserRecord* authUser(Request* r) {
    if (r->token.empty()) return nullptr;
    Session s;
    if (!sessions.get(r->token, s)) return nullptr;
    if (s.expiresAt < nowSec()) {
        sessions.remove(r->token);
        return nullptr;
    }
    UserRecord* u = getUser(s.userId);
    if (u == nullptr || (u->flags & FLAG_BANNED)) return nullptr;
    return u;
}

// start-up rebuild from files
void loadConfig() {
    for (int id = 1; id <= SETTING_COUNT; id++) settings[id] = SETTING_DEFAULT[id];
    for (u32 i = 0; i < store.config.recordCount; i++) {
        u8 b[CONFIG_SIZE];
        if (!store.config.readRecord(i, b)) continue;
        int id = getU16(b, 0);
        int value = (int)getU32(b, 4);
        if (id >= 1 && id <= SETTING_COUNT && value >= SETTING_MIN[id] && value <= SETTING_MAX[id])
            settings[id] = value;
    }
    // record (id - 1) holds setting id; add the missing ones with defaults
    for (int id = (int)store.config.recordCount + 1; id <= SETTING_COUNT; id++) {
        u8 b[CONFIG_SIZE];
        packConfig((u16)id, settings[id], b);
        store.config.appendRecord(b);
    }
}

void saveSetting(int id) {
    u8 b[CONFIG_SIZE];
    packConfig((u16)id, settings[id], b);
    store.config.writeRecord((u32)(id - 1), b);
}

void loadEverything() {
    loadConfig();

    for (u32 i = 0; i < store.users.recordCount; i++) {
        u8 b[USER_SIZE];
        UserRecord* u = new UserRecord;
        memset(u, 0, sizeof(UserRecord));
        if (store.users.readRecord(i, b)) unpackUser(b, *u);
        u->userId = i;
        users.pushBack(u);
        std::string name = u->username;
        userByName.put(name, (int)i);
        directory.insert(name, (int)i);
        if (!(u->flags & FLAG_BOT)) leaderboard.insert(u->score, (int)i);
        friendGraph.ensureUser((int)i);
    }

    for (u32 i = 0; i < store.friends.recordCount; i++) {
        u8 b[FRIEND_SIZE];
        if (!store.friends.readRecord(i, b)) continue;
        int a = (int)getU32(b, 0), c = (int)getU32(b, 4);
        if (a < users.size() && c < users.size()) friendGraph.addEdge(a, c);
    }

    for (u32 i = 0; i < store.banned.recordCount; i++) {
        u8 b[BANNED_SIZE];
        if (!store.banned.readRecord(i, b) || b[0] == 0) continue;   // empty = unbanned
        b[23] = 0;
        std::string name = (const char*)b;
        bannedBloom.add(name);
        bannedExact.put(name, (int)i);
    }

    for (u32 i = 0; i < store.games.recordCount; i++) {
        u8 b[GAME_SIZE];
        GameRecord g;
        if (!store.games.readRecord(i, b)) continue;
        unpackGame(b, g);
        timeline.insert(g.endTime, (int)g.gameId);
    }

    if (store.events.recordCount > 0) {
        u8 b[EVENT_SIZE];
        EventRecord e;
        if (store.events.readRecord(store.events.recordCount - 1, b)) {
            unpackEvent(b, e);
            eventSeq = e.seq;
        }
    }
    printf("Loaded %d users, %u friendships, %u bans, %u finished games\n",
           users.size(), store.friends.recordCount, store.banned.recordCount, store.games.recordCount);
}

// rooms
Room* findRoom(int id) {
    for (int i = 0; i < rooms.size(); i++)
        if (rooms.get(i)->id == id) return rooms.get(i);
    return nullptr;
}

Room* roomOfUser(int userId) {
    for (int i = 0; i < rooms.size(); i++)
        if (findPlayer(*rooms.get(i), userId) != nullptr) return rooms.get(i);
    return nullptr;
}

void deleteRoom(Room* room) {
    for (int i = 0; i < rooms.size(); i++) {
        if (rooms.get(i) == room) {
            rooms.removeAt(i);
            delete room;
            return;
        }
    }
}

void scheduleTimer(Room* room) {
    room->turnDeadlineMs = nowMs() + (u64)settings[S_TURN_TIMER] * 1000;
    TimerEntry t;
    t.deadlineMs = room->turnDeadlineMs;
    t.roomId = room->id;
    t.turnNo = room->turnNo;
    timers.insert(t);
}

Player* addPlayerToRoom(Room* room, UserRecord* u) {
    Player* p = new Player;
    p->userId = (int)u->userId;
    p->name = u->username;
    p->isBot = (u->flags & FLAG_BOT) != 0;
    room->players.pushBack(p);
    return p;
}

// The game is over: scores, events.log, Huffman archive, index, games.bin, skip list.
void endGame(Room* room, int winnerId) {
    int points = 0;
    for (int i = 0; i < room->players.size(); i++)
        if (room->players.get(i)->userId != winnerId) points += handPoints(*room->players.get(i));
    addEvent(*room, winnerId, ACT_END, NO_CARD, 0);

    // 1. scores + AVL leaderboard
    for (int i = 0; i < room->players.size(); i++) {
        UserRecord* u = getUser(room->players.get(i)->userId);
        if (u == nullptr) continue;
        bool onBoard = !(u->flags & FLAG_BOT);
        if (onBoard) leaderboard.remove(u->score, (int)u->userId);
        u->games++;
        if ((int)u->userId == winnerId) { u->wins++; u->score += points; }
        if (onBoard) leaderboard.insert(u->score, (int)u->userId);
        saveUser(u);
    }

    // 2. events.log (append-only) and the raw bytes of this game
    u32 gameId = store.games.recordCount;
    DynArray<u8> raw;
    for (int i = 0; i < room->log.size(); i++) {
        RoomEvent* re = room->log.get(i);
        EventRecord e;
        e.seq = ++eventSeq;
        e.timeMs = re->timeMs;
        e.gameId = gameId;
        e.playerId = (u32)re->playerId;
        e.action = (u8)re->action;
        e.card = (u8)re->card;
        e.arg = (u8)re->arg;
        u8 b[EVENT_SIZE];
        packEvent(e, b);
        store.events.appendRecord(b);
        for (int k = 0; k < EVENT_SIZE; k++) raw.pushBack(b[k]);
    }

    // 3. Huffman block -> replays.huf, offset -> replays.idx
    HuffmanBlock hb;
    Huffman::encode(raw, hb);
    u32 blockLen = 0;
    u64 offset = writeReplayBlock(store.huf, gameId, (u32)raw.size(), hb, blockLen);
    u8 ib[IDX_SIZE];
    packIdx(gameId, offset, blockLen, ib);
    store.idx.appendRecord(ib);

    // 4. games.bin + skip list
    GameRecord g;
    memset(&g, 0, sizeof(GameRecord));
    g.gameId = gameId;
    strncpy(g.roomName, room->name.c_str(), 23);
    g.startTime = room->startTime;
    g.endTime = nowSec();
    g.winnerId = (u32)winnerId;
    g.players = (u8)room->players.size();
    g.eventCount = (u32)room->log.size();
    g.rawBytes = (u32)raw.size();
    g.compBytes = blockLen;
    u8 gb[GAME_SIZE];
    packGame(g, gb);
    store.games.appendRecord(gb);
    timeline.insert(g.endTime, (int)gameId);

    room->playing = false;
    room->ring.clear();
    room->turnNo++;                       // old timers become stale
    room->lastWinnerName = userName(winnerId) + " won " + std::to_string(points) + " points";
}

// Remove a user from a room. Returns true if the room was deleted.
bool leaveRoom(Room* room, int userId) {
    if (room->playing) {
        removeFromGame(*room, userId);
        removePlayerRecord(*room, userId);
        if (room->players.size() == 1) endGame(room, room->players.get(0)->userId);
        else if (room->players.size() >= 2) scheduleTimer(room);
    } else {
        removePlayerRecord(*room, userId);
    }
    if (room->players.size() == 0) {
        deleteRoom(room);
        return true;
    }
    if (room->hostId == userId) room->hostId = room->players.get(0)->userId;
    return false;
}

std::string roomSummaryJson(Room* room) {
    return "{\"id\":" + jnum(room->id) + ",\"name\":" + jstr(room->name) +
           ",\"players\":" + jnum(room->players.size()) + ",\"max\":" + jnum(settings[S_MAX_PLAYERS]) +
           ",\"playing\":" + jbool(room->playing) + ",\"host\":" + jstr(userName(room->hostId)) + "}";
}

// comparators
bool roomNameLess(Room* const& a, Room* const& b) { return toLower(a->name) < toLower(b->name); }
bool roomPlayersLess(Room* const& a, Room* const& b) { return a->players.size() > b->players.size(); }
bool cardFaceLess(const int& a, const int& b) { return cardFace(a) < cardFace(b); }
bool cardColorLess(const int& a, const int& b) { return cardColor(a) < cardColor(b); }
bool suggestionLess(const Suggestion& a, const Suggestion& b) { return a.mutual > b.mutual; }

// handlers: accounts
void handleSignup(Request* r) {
    std::string name = toLower(trim(jsonGetString(r->body, "username")));
    std::string password = jsonGetString(r->body, "password");
    if (!validUsername(name)) return replyError(r, 400, "Username must be 3-20 characters: letters, digits or _");
    if (password.size() < 6 || password.size() > 64) return replyError(r, 400, "Password must be 6-64 characters");
    // Bloom filter first (cheap). "Maybe" is confirmed by the exact hash table.
    if (bannedBloom.mightContain(name) && bannedExact.contains(name))
        return replyError(r, 403, "This username is not allowed");
    if (userByName.contains(name)) return replyError(r, 409, "Username already taken");

    u8 flags = (users.size() == 0) ? FLAG_ADMIN : 0;   // the very first account is the admin
    UserRecord* u = createUser(name, password, flags);
    reply(r, 201, "{\"ok\":true,\"userId\":" + jnum(u->userId) + ",\"admin\":" + jbool(flags & FLAG_ADMIN) +
                  ",\"message\":\"Account created. Please sign in.\"}");
}

void handleLogin(Request* r) {
    std::string name = toLower(trim(jsonGetString(r->body, "username")));
    std::string password = jsonGetString(r->body, "password");
    int id;
    if (!userByName.get(name, id)) return replyError(r, 401, "Wrong username or password");
    UserRecord* u = getUser(id);
    if (u == nullptr) return replyError(r, 401, "Wrong username or password");
    u8 hash[32];
    hashPassword(u->salt, password, hash);
    if (memcmp(hash, u->passHash, 32) != 0) return replyError(r, 401, "Wrong username or password");
    if (u->flags & FLAG_BANNED) return replyError(r, 403, "This account is banned");
    if (u->flags & FLAG_BOT) return replyError(r, 403, "Bot accounts cannot sign in");

    u8 raw[16];
    randomBytes(raw, 16);
    std::string token = toHex(raw, 16);          // 128-bit random token
    Session s;
    s.userId = id;
    s.expiresAt = nowSec() + (u64)settings[S_SESSION_TTL] * 60;
    sessions.put(token, s);
    reply(r, 200, "{\"token\":" + jstr(token) + ",\"userId\":" + jnum(id) + ",\"username\":" + jstr(u->username) +
                  ",\"admin\":" + jbool(u->flags & FLAG_ADMIN) + ",\"pollIntervalMs\":" + jnum(settings[S_POLL_MS]) + "}");
}

void handleLogout(Request* r) {
    sessions.remove(r->token);
    reply(r, 200, "{\"ok\":true}");
}

void handleMe(Request* r, UserRecord* me) {
    Room* room = roomOfUser((int)me->userId);
    reply(r, 200, "{\"userId\":" + jnum(me->userId) + ",\"username\":" + jstr(me->username) +
                  ",\"admin\":" + jbool(me->flags & FLAG_ADMIN) + ",\"score\":" + jnum(me->score) +
                  ",\"wins\":" + jnum(me->wins) + ",\"games\":" + jnum(me->games) +
                  ",\"rank\":" + jnum(leaderboard.rankOf(me->score, (int)me->userId)) +
                  ",\"roomId\":" + jnum(room ? room->id : -1) +
                  ",\"pollIntervalMs\":" + jnum(settings[S_POLL_MS]) +
                  ",\"appLock\":" + jnum(settings[S_APP_LOCK]) + "}");
}

// handlers: rooms
void handleListRooms(Request* r) {
    std::string q = toLower(queryParam(r->query, "q"));
    std::string sort = queryParam(r->query, "sort");
    DynArray<Room*> list;
    for (int i = 0; i < rooms.size(); i++) {
        Room* room = rooms.get(i);
        if (q.empty() || toLower(room->name).find(q) != std::string::npos) list.pushBack(room);
    }
    if (sort == "players") mergeSort(list, roomPlayersLess);
    else if (sort == "name") mergeSort(list, roomNameLess);
    std::string json = "{\"rooms\":[";
    for (int i = 0; i < list.size(); i++) {
        if (i > 0) json += ",";
        json += roomSummaryJson(list.get(i));
    }
    json += "],\"pollIntervalMs\":" + jnum(settings[S_POLL_MS]) + "}";
    reply(r, 200, json);
}

void handleCreateRoom(Request* r, UserRecord* me) {
    std::string name = trim(jsonGetString(r->body, "name"));
    if (name.empty() || name.size() > 20) return replyError(r, 400, "Room name must be 1-20 characters");
    if (roomOfUser((int)me->userId) != nullptr) return replyError(r, 409, "You are already in a room. Leave it first.");
    if (rooms.size() >= 200) return replyError(r, 503, "Too many rooms right now");
    Room* room = new Room;
    room->id = nextRoomId++;
    room->name = name;
    room->hostId = (int)me->userId;
    addPlayerToRoom(room, me);
    rooms.pushBack(room);
    reply(r, 201, "{\"ok\":true,\"roomId\":" + jnum(room->id) + "}");
}

void handleJoin(Request* r, UserRecord* me, Room* room) {
    Room* current = roomOfUser((int)me->userId);
    if (current == room) return reply(r, 200, "{\"ok\":true,\"roomId\":" + jnum(room->id) + "}");
    if (current != nullptr) return replyError(r, 409, "You are already in another room. Leave it first.");
    if (room->playing) return replyError(r, 409, "Game already started");
    if (room->players.size() >= settings[S_MAX_PLAYERS]) return replyError(r, 409, "Room is full");
    addPlayerToRoom(room, me);
    reply(r, 200, "{\"ok\":true,\"roomId\":" + jnum(room->id) + "}");
}

void handleLeave(Request* r, UserRecord* me, Room* room) {
    if (findPlayer(*room, (int)me->userId) == nullptr) return replyError(r, 400, "You are not in this room");
    leaveRoom(room, (int)me->userId);
    reply(r, 200, "{\"ok\":true}");
}

void handleStart(Request* r, UserRecord* me, Room* room) {
    if (room->hostId != (int)me->userId) return replyError(r, 403, "Only the host can start the game");
    if (room->playing) return replyError(r, 409, "Game already started");
    if (room->players.size() < 2) return replyError(r, 400, "You need at least 2 players");
    startGame(*room, settings[S_HAND]);
    scheduleTimer(room);
    reply(r, 200, "{\"ok\":true}");
}

// Checks shared by play / draw: in room, game running, my turn.
Player* myTurnPlayer(Request* r, UserRecord* me, Room* room) {
    Player* p = findPlayer(*room, (int)me->userId);
    if (p == nullptr) { replyError(r, 400, "You are not in this room"); return nullptr; }
    if (!room->playing) { replyError(r, 409, "The game has not started"); return nullptr; }
    if (room->ring.current() != (int)me->userId) { replyError(r, 409, "Not your turn"); return nullptr; }
    return p;
}

void handlePlay(Request* r, UserRecord* me, Room* room) {
    Player* p = myTurnPlayer(r, me, room);
    if (p == nullptr) return;
    long long card = -1, color = -1;
    if (!jsonGetInt(r->body, "card", card) || card < 0 || card >= DECK_SIZE) return replyError(r, 400, "Invalid card");
    jsonGetInt(r->body, "color", color);
    std::string err;
    int result = playCard(*room, *p, (int)card, (int)color, settings[S_UNO_PENALTY], err);
    if (result < 0) return replyError(r, 400, err);
    if (result == 1) endGame(room, p->userId);
    else scheduleTimer(room);
    reply(r, 200, "{\"ok\":true,\"won\":" + jbool(result == 1) + "}");
}

void handleDraw(Request* r, UserRecord* me, Room* room) {
    Player* p = myTurnPlayer(r, me, room);
    if (p == nullptr) return;
    drawAndPass(*room, *p, ACT_DRAW);
    scheduleTimer(room);
    reply(r, 200, "{\"ok\":true}");
}

void handleUno(Request* r, UserRecord* me, Room* room) {
    Player* p = findPlayer(*room, (int)me->userId);
    if (p == nullptr) return replyError(r, 400, "You are not in this room");
    if (!room->playing) return replyError(r, 409, "The game has not started");
    if (p->hand.size() > 2) return replyError(r, 400, "You can call UNO only with 1 or 2 cards");
    if (!p->saidUno) {
        p->saidUno = true;
        addEvent(*room, p->userId, ACT_UNO, NO_CARD, 0);
    }
    reply(r, 200, "{\"ok\":true}");
}

// X per Y limit, counted in the user record (survives a restart).
void handleEmote(Request* r, UserRecord* me, Room* room) {
    if (findPlayer(*room, (int)me->userId) == nullptr) return replyError(r, 400, "You are not in this room");
    long long emote = -1;
    if (!jsonGetInt(r->body, "emote", emote) || emote < 0 || emote > 5) return replyError(r, 400, "Unknown emote");

    u64 now = nowSec();
    u64 windowLen = (u64)settings[S_LIMIT_Y];
    if (now < me->limitWindowStart || now - me->limitWindowStart >= windowLen) {
        me->limitWindowStart = now;
        me->limitCount = 0;
    }
    long long resetIn = (long long)(me->limitWindowStart + windowLen - now);
    if (me->limitCount >= settings[S_LIMIT_X])
        return replyError(r, 429, "Limit reached, resets in " + jnum(resetIn) + " s");
    me->limitCount++;
    saveUser(me);
    addEvent(*room, (int)me->userId, ACT_EMOTE, NO_CARD, (int)emote);
    int left = settings[S_LIMIT_X] - me->limitCount;
    reply(r, 200, "{\"ok\":true,\"left\":" + jnum(left) + ",\"resetIn\":" + jnum(resetIn) +
                  ",\"message\":" + jstr(jnum(left) + " emotes left, resets in " + jnum(resetIn) + " s") + "}");
}

// Sort my hand: merge sort by face, then a STABLE merge sort by colour.
void handleSortHand(Request* r, UserRecord* me, Room* room) {
    Player* p = findPlayer(*room, (int)me->userId);
    if (p == nullptr) return replyError(r, 400, "You are not in this room");
    mergeSort(p->hand, cardFaceLess);
    mergeSort(p->hand, cardColorLess);
    reply(r, 200, "{\"ok\":true}");
}

void handleState(Request* r, UserRecord* me, Room* room) {
    int myId = (int)me->userId;
    if (findPlayer(*room, myId) == nullptr) return replyError(r, 403, "You are not in this room");
    long long since = 0;
    parseLong(queryParam(r->query, "since"), since);
    u64 now = nowMs();

    std::string json = "{\"room\":" + roomSummaryJson(room);
    json += ",\"me\":" + jnum(myId);
    json += ",\"hostId\":" + jnum(room->hostId);
    json += ",\"playing\":" + jbool(room->playing);
    json += ",\"turn\":" + jnum(room->playing ? room->ring.current() : -1);
    json += ",\"clockwise\":" + jbool(room->ring.isClockwise());
    json += ",\"turnNo\":" + jnum(room->turnNo);
    long long left = (room->playing && room->turnDeadlineMs > now) ? (long long)((room->turnDeadlineMs - now) / 1000) : 0;
    json += ",\"secondsLeft\":" + jnum(left);
    json += ",\"topCard\":" + jnum(room->discard.isEmpty() ? -1 : room->discard.peek());
    json += ",\"currentColor\":" + jnum(room->currentColor);
    json += ",\"drawPile\":" + jnum(room->drawPile.size());
    json += ",\"lastResult\":" + jstr(room->lastWinnerName);
    json += ",\"pollIntervalMs\":" + jnum(settings[S_POLL_MS]);

    json += ",\"players\":[";
    for (int i = 0; i < room->players.size(); i++) {
        Player* p = room->players.get(i);
        if (i > 0) json += ",";
        json += "{\"userId\":" + jnum(p->userId) + ",\"name\":" + jstr(p->name) + ",\"cards\":" + jnum(p->hand.size()) +
                ",\"saidUno\":" + jbool(p->saidUno) + ",\"bot\":" + jbool(p->isBot) + "}";
    }
    json += "],\"hand\":[";
    Player* mine = findPlayer(*room, myId);
    for (int i = 0; i < mine->hand.size(); i++) {
        if (i > 0) json += ",";
        json += jnum(mine->hand.get(i));
    }
    json += "],\"matrix\":[";
    for (int row = 0; row < 5; row++) {
        if (row > 0) json += ",";
        json += "[";
        for (int col = 0; col < 13; col++) {
            if (col > 0) json += ",";
            json += jnum(room->seen.get(row, col));
        }
        json += "]";
    }
    json += "],\"events\":[";
    bool first = true;
    int lastSeq = room->nextSeq;
    for (int i = 0; i < room->log.size(); i++) {
        RoomEvent* e = room->log.get(i);
        if (e->seq <= since) continue;
        // other players must not see which card someone drew
        int card = e->card;
        if ((e->action == ACT_DRAW || e->action == ACT_TIMEOUT) && e->playerId != myId) card = NO_CARD;
        if (!first) json += ",";
        first = false;
        json += "{\"seq\":" + jnum(e->seq) + ",\"player\":" + jnum(e->playerId) + ",\"name\":" + jstr(userName(e->playerId)) +
                ",\"action\":" + jnum(e->action) + ",\"card\":" + jnum(card) + ",\"arg\":" + jnum(e->arg) + "}";
    }
    json += "],\"lastSeq\":" + jnum(lastSeq) + "}";
    reply(r, 200, json);
}

// handlers: leaderboard / players
void handleLeaderboard(Request* r, UserRecord* me) {
    long long top = 10;
    parseLong(queryParam(r->query, "top"), top);
    if (top < 1) top = 1;
    if (top > 100) top = 100;
    DynArray<int> ids;
    leaderboard.topN((int)top, ids);
    std::string json = "{\"top\":[";
    bool first = true;
    for (int i = 0; i < ids.size(); i++) {
        UserRecord* u = getUser(ids.get(i));
        if (u == nullptr) continue;
        if (!first) json += ",";
        first = false;
        json += "{\"rank\":" + jnum(i + 1) + ",\"userId\":" + jnum(u->userId) + ",\"name\":" + jstr(u->username) +
                ",\"score\":" + jnum(u->score) + ",\"wins\":" + jnum(u->wins) + ",\"games\":" + jnum(u->games) + "}";
    }
    json += "],\"total\":" + jnum(leaderboard.size());
    if (queryParam(r->query, "me") == "1")
        json += ",\"me\":{\"rank\":" + jnum(leaderboard.rankOf(me->score, (int)me->userId)) + ",\"score\":" + jnum(me->score) + "}";
    json += "}";
    reply(r, 200, json);
}

std::string userListJson(DynArray<int>& ids, int myId) {
    std::string json = "[";
    bool first = true;
    for (int i = 0; i < ids.size(); i++) {
        UserRecord* u = getUser(ids.get(i));
        if (u == nullptr || (u->flags & FLAG_BOT)) continue;
        if (!first) json += ",";
        first = false;
        json += "{\"userId\":" + jnum(u->userId) + ",\"name\":" + jstr(u->username) + ",\"score\":" + jnum(u->score) +
                ",\"friend\":" + jbool(friendGraph.hasEdge(myId, (int)u->userId)) + ",\"you\":" + jbool((int)u->userId == myId) + "}";
    }
    return json + "]";
}

void handlePlayers(Request* r, UserRecord* me) {
    std::string q = toLower(trim(queryParam(r->query, "q")));
    DynArray<int> ids;
    if (q.empty()) directory.inOrder(ids, 50);       // alphabetical directory
    else directory.prefixSearch(q, ids, 20);
    reply(r, 200, "{\"players\":" + userListJson(ids, (int)me->userId) + "}");
}

// handlers: friends
void handleFriendAdd(Request* r, UserRecord* me) {
    std::string name = toLower(trim(jsonGetString(r->body, "username")));
    int other;
    if (!userByName.get(name, other) || isBot(other)) return replyError(r, 404, "No player with that name");
    if (other == (int)me->userId) return replyError(r, 400, "You cannot add yourself");
    if (friendGraph.hasEdge((int)me->userId, other)) return replyError(r, 409, "You are already friends");
    if (!friendGraph.addEdge((int)me->userId, other)) return replyError(r, 400, "Could not add friend");
    u8 b[FRIEND_SIZE];
    packFriend(me->userId, (u32)other, nowSec(), b);
    store.friends.appendRecord(b);
    reply(r, 200, "{\"ok\":true,\"message\":" + jstr("You and " + name + " are now friends") + "}");
}

void handleFriendList(Request* r, UserRecord* me) {
    DynArray<int> ids;
    friendGraph.neighbors((int)me->userId, ids);
    reply(r, 200, "{\"friends\":" + userListJson(ids, (int)me->userId) + "}");
}

void handleFriendSuggest(Request* r, UserRecord* me) {
    DynArray<Suggestion> list;
    friendGraph.bfsSuggestions((int)me->userId, list);
    mergeSort(list, suggestionLess);          // most mutual friends first
    std::string json = "{\"suggestions\":[";
    bool first = true;
    int shown = 0;
    for (int i = 0; i < list.size() && shown < 10; i++) {
        Suggestion s = list.get(i);
        UserRecord* u = getUser(s.userId);
        if (u == nullptr || (u->flags & FLAG_BOT)) continue;
        if (!first) json += ",";
        first = false;
        shown++;
        json += "{\"userId\":" + jnum(s.userId) + ",\"name\":" + jstr(u->username) + ",\"mutual\":" + jnum(s.mutual) + "}";
    }
    reply(r, 200, json + "]}");
}

void handleFriendCircle(Request* r, UserRecord* me) {
    DynArray<int> ids;
    friendGraph.dfsCircle((int)me->userId, ids);
    reply(r, 200, "{\"circle\":" + userListJson(ids, (int)me->userId) + "}");
}

// handlers: replays
bool readGame(int gameId, GameRecord& g) {
    if (gameId < 0 || (u32)gameId >= store.games.recordCount) return false;
    u8 b[GAME_SIZE];
    if (!store.games.readRecord((u32)gameId, b)) return false;
    unpackGame(b, g);
    return true;
}

std::string gameJson(GameRecord& g) {
    return "{\"gameId\":" + jnum(g.gameId) + ",\"room\":" + jstr(g.roomName) + ",\"startTime\":" + jnum((long long)g.startTime) +
           ",\"endTime\":" + jnum((long long)g.endTime) + ",\"winner\":" + jstr(userName((int)g.winnerId)) +
           ",\"players\":" + jnum(g.players) + ",\"events\":" + jnum(g.eventCount) +
           ",\"rawBytes\":" + jnum(g.rawBytes) + ",\"compBytes\":" + jnum(g.compBytes) + "}";
}

void handleReplayList(Request* r) {
    std::string fromStr = queryParam(r->query, "from");
    std::string toStr = queryParam(r->query, "to");
    DynArray<int> ids;
    long long from = 0, to = 0;
    if (parseLong(fromStr, from) && parseLong(toStr, to)) {
        if (from < 0) from = 0;
        if (to < 0) to = 0;
        if (from > to) { long long t = from; from = to; to = t; }
        timeline.rangeQuery((u64)from, (u64)to, ids);
    } else {
        timeline.latest(20, ids);
    }
    std::string json = "{\"games\":[";
    long long rawTotal = 0, compTotal = 0;
    bool first = true;
    for (int i = 0; i < ids.size() && i < 100; i++) {
        GameRecord g;
        if (!readGame(ids.get(i), g)) continue;
        if (!first) json += ",";
        first = false;
        json += gameJson(g);
        rawTotal += g.rawBytes;
        compTotal += g.compBytes;
    }
    json += "],\"rawTotal\":" + jnum(rawTotal) + ",\"compTotal\":" + jnum(compTotal) + "}";
    reply(r, 200, json);
}

void handleReplay(Request* r, int gameId) {
    GameRecord g;
    if (!readGame(gameId, g) || (u32)gameId >= store.idx.recordCount) return replyError(r, 404, "Replay not found");
    u8 ib[IDX_SIZE];
    if (!store.idx.readRecord((u32)gameId, ib)) return replyError(r, 500, "Replay index is damaged");
    u64 offset = getU64(ib, 4);
    u32 len = getU32(ib, 12);
    u32 blockGame = 0, rawLen = 0;
    HuffmanBlock hb;
    if (!readReplayBlock(store.huf, offset, len, blockGame, rawLen, hb) || (int)blockGame != gameId)
        return replyError(r, 500, "Replay file is damaged");
    DynArray<u8> raw;
    if (!Huffman::decode(hb, rawLen, raw) || (u32)raw.size() != rawLen)
        return replyError(r, 500, "Could not decode this replay");

    std::string json = "{\"game\":" + gameJson(g) + ",\"events\":[";
    int count = raw.size() / EVENT_SIZE;
    for (int i = 0; i < count; i++) {
        u8 b[EVENT_SIZE];
        for (int k = 0; k < EVENT_SIZE; k++) b[k] = raw.get(i * EVENT_SIZE + k);
        EventRecord e;
        unpackEvent(b, e);
        if (i > 0) json += ",";
        json += "{\"seq\":" + jnum((long long)e.seq) + ",\"time\":" + jnum((long long)e.timeMs) +
                ",\"player\":" + jnum((int)e.playerId) + ",\"name\":" + jstr(userName((int)e.playerId)) +
                ",\"action\":" + jnum(e.action) + ",\"card\":" + jnum(e.card) + ",\"arg\":" + jnum(e.arg) + "}";
    }
    reply(r, 200, json + "]}");
}

// handlers: admin
void handleGetConfig(Request* r) {
    std::string json = "{\"settings\":[";
    for (int id = 1; id <= SETTING_COUNT; id++) {
        if (id > 1) json += ",";
        json += "{\"id\":" + jnum(id) + ",\"name\":" + jstr(SETTING_NAMES[id]) + ",\"value\":" + jnum(settings[id]) +
                ",\"min\":" + jnum(SETTING_MIN[id]) + ",\"max\":" + jnum(SETTING_MAX[id]) +
                ",\"default\":" + jnum(SETTING_DEFAULT[id]) + "}";
    }
    json += "],\"testMode\":" + jbool(testMode) + ",\"rooms\":" + jnum(rooms.size()) +
            ",\"users\":" + jnum(users.size()) + ",\"sessions\":" + jnum(sessions.size()) + "}";
    reply(r, 200, json);
}

void handlePutConfig(Request* r) {
    long long newValue[SETTING_COUNT + 1];
    bool given[SETTING_COUNT + 1];
    bool any = false;
    // 1. validate everything first, so a bad value changes nothing
    for (int id = 1; id <= SETTING_COUNT; id++) {
        given[id] = jsonGetInt(r->body, SETTING_NAMES[id], newValue[id]);
        if (!given[id]) continue;
        any = true;
        if (newValue[id] < SETTING_MIN[id] || newValue[id] > SETTING_MAX[id])
            return replyError(r, 400, std::string(SETTING_NAMES[id]) + " must be between " +
                              jnum(SETTING_MIN[id]) + " and " + jnum(SETTING_MAX[id]));
    }
    if (!any) return replyError(r, 400, "No settings given");
    // 2. apply + save to config.bin (the worker reads settings[] on every request)
    for (int id = 1; id <= SETTING_COUNT; id++) {
        if (!given[id]) continue;
        settings[id] = (int)newValue[id];
        saveSetting(id);
    }
    handleGetConfig(r);
}

void handleBan(Request* r, UserRecord* me) {
    std::string name = toLower(trim(jsonGetString(r->body, "username")));
    if (!validUsername(name)) return replyError(r, 400, "Names are 3-20 characters: letters, digits or _");
    if (bannedExact.contains(name)) return replyError(r, 409, "This name is already banned");
    int uid;
    bool exists = userByName.get(name, uid);
    if (exists && uid == (int)me->userId) return replyError(r, 400, "You cannot ban yourself");
    if (exists && (getUser(uid)->flags & FLAG_ADMIN)) return replyError(r, 400, "Admins cannot be banned");

    u8 b[BANNED_SIZE];
    packBanned(name, b);
    u32 rec = store.banned.appendRecord(b);
    bannedBloom.add(name);
    bannedExact.put(name, (int)rec);
    if (exists) {
        UserRecord* u = getUser(uid);
        u->flags |= FLAG_BANNED;
        saveUser(u);
        Room* room = roomOfUser(uid);
        if (room != nullptr) leaveRoom(room, uid);
    }
    reply(r, 200, "{\"ok\":true,\"message\":" + jstr(exists ? name + " is banned" : name + " is now a reserved name") + "}");
}

void handleUnban(Request* r) {
    std::string name = toLower(trim(jsonGetString(r->body, "username")));
    int rec;
    if (!bannedExact.get(name, rec)) return replyError(r, 404, "This name is not banned");
    u8 empty[BANNED_SIZE];
    memset(empty, 0, BANNED_SIZE);
    store.banned.writeRecord((u32)rec, empty);   // empty record = removed (Bloom is rebuilt at start-up)
    bannedExact.remove(name);
    int uid;
    if (userByName.get(name, uid)) {
        UserRecord* u = getUser(uid);
        u->flags &= (u8)~FLAG_BANNED;
        saveUser(u);
    }
    reply(r, 200, "{\"ok\":true,\"message\":" + jstr(name + " is unbanned") + "}");
}

// Test mode (bonus): a room with 3 bots that play random legal moves forever.
void handleTestMode(Request* r) {
    long long on = 0;
    jsonGetInt(r->body, "on", on);
    testMode = (on != 0);
    if (!testMode) return reply(r, 200, "{\"ok\":true,\"testMode\":false,\"message\":\"Test mode off. Bot rooms will close.\"}");

    Room* room = new Room;
    room->id = nextRoomId++;
    room->name = "Bot test " + jnum(room->id);
    for (int n = 1; n <= 60 && room->players.size() < 3; n++) {
        std::string name = "bot_" + jnum(n);
        int id;
        UserRecord* bot = nullptr;
        if (userByName.get(name, id)) {
            bot = getUser(id);
            if (bot == nullptr || !(bot->flags & FLAG_BOT) || roomOfUser(id) != nullptr) continue;
        } else {
            u8 pw[16];
            randomBytes(pw, 16);
            bot = createUser(name, toHex(pw, 16), FLAG_BOT);
        }
        addPlayerToRoom(room, bot);
    }
    if (room->players.size() < 2) {
        delete room;
        return replyError(r, 500, "Could not create bots");
    }
    room->hostId = room->players.get(0)->userId;
    rooms.pushBack(room);
    startGame(*room, settings[S_HAND]);
    scheduleTimer(room);
    reply(r, 200, "{\"ok\":true,\"testMode\":true,\"roomId\":" + jnum(room->id) +
                  ",\"message\":\"Bot room started. Open the lobby to watch the replays grow.\"}");
}

// router
// "/api/rooms/12/play" -> id 12, action "play"
bool parseRoomPath(const std::string& path, int& id, std::string& action) {
    const std::string prefix = "/api/rooms/";
    if (path.compare(0, prefix.size(), prefix) != 0) return false;
    std::string rest = path.substr(prefix.size());
    size_t slash = rest.find('/');
    std::string idPart = (slash == std::string::npos) ? rest : rest.substr(0, slash);
    action = (slash == std::string::npos) ? "" : rest.substr(slash + 1);
    long long v;
    if (!parseLong(idPart, v) || v < 0 || v > 1000000000) return false;
    id = (int)v;
    return true;
}

void handleRequest(Request* r) {
    const std::string& m = r->method;
    const std::string& p = r->path;
    int lock = settings[S_APP_LOCK];
    bool adminPath = p.compare(0, 7, "/admin/") == 0;

    if (p == "/api/health") return reply(r, 200, "{\"ok\":true,\"service\":\"UNO Arena\"}");
    if (lock == 2 && !adminPath && p != "/api/login" && p != "/api/logout" && p != "/api/me")
        return replyError(r, 503, "Game paused by moderator");

    if (m == "POST" && p == "/api/signup") return handleSignup(r);
    if (m == "POST" && p == "/api/login") return handleLogin(r);

    UserRecord* me = authUser(r);
    if (me == nullptr) return replyError(r, 401, "Please sign in again (session missing or expired)");

    if (adminPath) {
        if (!(me->flags & FLAG_ADMIN)) return replyError(r, 403, "Admins only");
        if (m == "GET" && p == "/admin/config") return handleGetConfig(r);
        if (m == "PUT" && p == "/admin/config") return handlePutConfig(r);
        if (m == "POST" && p == "/admin/ban") return handleBan(r, me);
        if (m == "POST" && p == "/admin/unban") return handleUnban(r);
        if (m == "POST" && p == "/admin/testmode") return handleTestMode(r);
        return replyError(r, 404, "Unknown admin route");
    }

    if (m == "POST" && p == "/api/logout") return handleLogout(r);
    if (m == "GET" && p == "/api/me") return handleMe(r, me);
    if (m == "GET" && p == "/api/rooms") return handleListRooms(r);
    if (m == "POST" && p == "/api/rooms") {
        if (lock == 1) return replyError(r, 403, "Read-only mode: new rooms and plays are paused");
        return handleCreateRoom(r, me);
    }
    if (m == "GET" && p == "/api/leaderboard") return handleLeaderboard(r, me);
    if (m == "GET" && p == "/api/players") return handlePlayers(r, me);
    if (m == "POST" && p == "/api/friends/add") return handleFriendAdd(r, me);
    if (m == "GET" && p == "/api/friends") return handleFriendList(r, me);
    if (m == "GET" && p == "/api/friends/suggest") return handleFriendSuggest(r, me);
    if (m == "GET" && p == "/api/friends/circle") return handleFriendCircle(r, me);
    if (m == "GET" && p == "/api/replays") return handleReplayList(r);
    if (m == "GET" && p.compare(0, 13, "/api/replays/") == 0) {
        long long id;
        if (!parseLong(p.substr(13), id) || id < 0 || id > 2000000000LL) return replyError(r, 400, "Invalid game id");
        return handleReplay(r, (int)id);
    }

    int roomId;
    std::string action;
    if (parseRoomPath(p, roomId, action)) {
        Room* room = findRoom(roomId);
        if (room == nullptr) return replyError(r, 404, "Room not found");
        if (m == "GET" && action == "state") return handleState(r, me, room);
        if (m == "POST" && action == "leave") return handleLeave(r, me, room);
        if (m == "POST" && action == "sort") return handleSortHand(r, me, room);
        bool gameAction = action == "join" || action == "start" || action == "play" ||
                          action == "draw" || action == "uno" || action == "emote";
        if (m == "POST" && gameAction && lock == 1)
            return replyError(r, 403, "Read-only mode: new rooms and plays are paused");
        if (m == "POST" && action == "join") return handleJoin(r, me, room);
        if (m == "POST" && action == "start") return handleStart(r, me, room);
        if (m == "POST" && action == "play") return handlePlay(r, me, room);
        if (m == "POST" && action == "draw") return handleDraw(r, me, room);
        if (m == "POST" && action == "uno") return handleUno(r, me, room);
        if (m == "POST" && action == "emote") return handleEmote(r, me, room);
    }
    replyError(r, 404, "Unknown route: " + m + " " + p);
}

// worker ticks
// Turn timers: the min-heap gives the earliest deadline in O(1).
void timerTick() {
    u64 now = nowMs();
    TimerEntry t;
    while (timers.peek(t) && t.deadlineMs <= now) {
        timers.extractMin(t);
        Room* room = findRoom(t.roomId);
        if (room == nullptr || !room->playing || room->turnNo != t.turnNo) continue;   // stale entry
        if (now < room->turnDeadlineMs) {                       // deadline was moved later
            TimerEntry again;
            again.deadlineMs = room->turnDeadlineMs; again.roomId = room->id; again.turnNo = room->turnNo;
            timers.insert(again);
            continue;
        }
        if (settings[S_APP_LOCK] == 2) {                        // paused: give a fresh timer
            scheduleTimer(room);
            continue;
        }
        Player* p = findPlayer(*room, room->ring.current());
        if (p == nullptr) continue;
        drawAndPass(*room, *p, ACT_TIMEOUT);                    // idle player auto-draws
        scheduleTimer(room);
    }
}

void botTick() {
    if (settings[S_APP_LOCK] == 2) return;
    u64 now = nowMs();
    for (int i = rooms.size() - 1; i >= 0; i--) {
        if (i >= rooms.size()) continue;
        Room* room = rooms.get(i);
        bool onlyBots = room->players.size() > 0;
        for (int k = 0; k < room->players.size(); k++)
            if (!room->players.get(k)->isBot) onlyBots = false;
        if (onlyBots && !testMode) { deleteRoom(room); continue; }
        if (now - room->lastActionMs < 1000) continue;          // bots wait 1 s between moves
        if (!room->playing) {
            if (onlyBots && room->players.size() >= 2) { startGame(*room, settings[S_HAND]); scheduleTimer(room); }
            continue;
        }
        Player* p = findPlayer(*room, room->ring.current());
        if (p == nullptr || !p->isBot) continue;
        int color;
        int card = botChooseCard(*room, *p, color);
        if (card < 0) {
            drawAndPass(*room, *p, ACT_DRAW);
            scheduleTimer(room);
            continue;
        }
        if (p->hand.size() == 2) { p->saidUno = true; addEvent(*room, p->userId, ACT_UNO, NO_CARD, 0); }
        std::string err;
        int result = playCard(*room, *p, card, color, settings[S_UNO_PENALTY], err);
        if (result == 1) endGame(room, p->userId);
        else if (result == 0) scheduleTimer(room);
    }
}

void sessionSweep() {
    DynArray<std::string> keys;
    sessions.collectKeys(keys);
    u64 now = nowSec();
    for (int i = 0; i < keys.size(); i++) {
        Session s;
        if (sessions.get(keys.get(i), s) && s.expiresAt < now) sessions.remove(keys.get(i));
    }
}

// ONE worker: applies every request in order, then ticks.
void workerLoop() {
    u64 lastSweep = nowMs();
    while (true) {
        Request* r = nullptr;
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            queueCv.wait_for(lock, std::chrono::milliseconds(100), [] { return !requestQueue.isEmpty(); });
            if (!requestQueue.dequeue(r)) r = nullptr;
        }
        if (r != nullptr) {
            try {
                handleRequest(r);
            } catch (...) {
                replyError(r, 500, "Server error, please try again");
            }
            std::lock_guard<std::mutex> guard(r->m);   // notify while holding the lock (I/O thread deletes r after)
            r->done = true;
            r->cv.notify_one();
        }
        try {
            timerTick();
            botTick();
            if (nowMs() - lastSweep >= 60000) { sessionSweep(); lastSweep = nowMs(); }
        } catch (...) {
            printf("tick error\n");
        }
    }
}

// HTTP layer
const char* statusText(int s) {
    switch (s) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default:  return "OK";
    }
}

std::string corsHeaders(const std::string& origin) {
    std::string h;
    if (allowedOrigin == "*") h += "Access-Control-Allow-Origin: *\r\n";
    else if (origin == allowedOrigin) h += "Access-Control-Allow-Origin: " + origin + "\r\nVary: Origin\r\n";
    h += "Access-Control-Allow-Methods: GET, POST, PUT, OPTIONS\r\n";
    h += "Access-Control-Allow-Headers: Content-Type, Authorization\r\n";
    h += "Access-Control-Max-Age: 600\r\n";
    return h;
}

void sendAll(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        ssize_t n = send(fd, data.data() + sent, data.size() - sent, 0);
        if (n <= 0) return;
        sent += (size_t)n;
    }
}

void sendResponse(int fd, int status, const std::string& body, const std::string& origin) {
    std::string out = "HTTP/1.1 " + std::to_string(status) + " " + statusText(status) + "\r\n";
    out += "Content-Type: application/json; charset=utf-8\r\n";
    out += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    out += "Cache-Control: no-store\r\n";
    out += "Connection: close\r\n";
    out += corsHeaders(origin);
    out += "\r\n";
    out += body;
    sendAll(fd, out);
}

// One I/O thread per connection.
void handleConnection(int fd) {
    timeval tv;
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    std::string data;
    char buf[4096];
    while (data.find("\r\n\r\n") == std::string::npos) {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0 || data.size() > (size_t)MAX_BODY) { close(fd); return; }
        data.append(buf, (size_t)n);
    }
    size_t headerEnd = data.find("\r\n\r\n");
    std::string head = data.substr(0, headerEnd);
    std::string body = data.substr(headerEnd + 4);

    // request line
    size_t lineEnd = head.find("\r\n");
    std::string requestLine = head.substr(0, lineEnd);
    size_t s1 = requestLine.find(' ');
    size_t s2 = requestLine.find(' ', s1 == std::string::npos ? 0 : s1 + 1);
    if (s1 == std::string::npos || s2 == std::string::npos) { close(fd); return; }
    std::string method = requestLine.substr(0, s1);
    std::string target = requestLine.substr(s1 + 1, s2 - s1 - 1);

    // headers
    long long contentLength = 0;
    std::string authorization, origin;
    size_t pos = (lineEnd == std::string::npos) ? head.size() : lineEnd + 2;
    while (pos < head.size()) {
        size_t next = head.find("\r\n", pos);
        if (next == std::string::npos) next = head.size();
        std::string line = head.substr(pos, next - pos);
        size_t colon = line.find(':');
        if (colon != std::string::npos) {
            std::string name = toLower(trim(line.substr(0, colon)));
            std::string value = trim(line.substr(colon + 1));
            if (name == "content-length") parseLong(value, contentLength);
            else if (name == "authorization") authorization = value;
            else if (name == "origin") origin = value;
        }
        pos = next + 2;
    }

    if (method == "OPTIONS") {                       // CORS pre-flight
        sendResponse(fd, 204, "", origin);
        close(fd);
        return;
    }
    if (allowedOrigin != "*" && !origin.empty() && origin != allowedOrigin) {
        sendResponse(fd, 403, "{\"error\":\"Origin not allowed\"}", origin);
        close(fd);
        return;
    }
    if (contentLength < 0 || contentLength > MAX_BODY) {
        sendResponse(fd, 413, "{\"error\":\"Request body too large\"}", origin);
        close(fd);
        return;
    }
    while ((long long)body.size() < contentLength) {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) { close(fd); return; }
        body.append(buf, (size_t)n);
    }
    body = body.substr(0, (size_t)contentLength);

    Request* r = new Request;
    r->method = method;
    size_t q = target.find('?');
    r->path = (q == std::string::npos) ? target : target.substr(0, q);
    r->query = (q == std::string::npos) ? "" : target.substr(q + 1);
    r->body = body;
    r->origin = origin;
    if (authorization.compare(0, 7, "Bearer ") == 0) r->token = trim(authorization.substr(7));

    bool queued;
    {
        std::lock_guard<std::mutex> guard(queueMutex);
        queued = requestQueue.enqueue(r);
    }
    if (!queued) {
        sendResponse(fd, 503, "{\"error\":\"Server busy, please try again\"}", origin);
    } else {
        queueCv.notify_one();
        std::unique_lock<std::mutex> lock(r->m);
        r->cv.wait(lock, [r] { return r->done; });
        lock.unlock();
        sendResponse(fd, r->status, r->response, origin);
    }
    delete r;
    close(fd);
}

// main
int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);
    srand((unsigned)(time(nullptr) ^ (getpid() << 8)));

    if (argc >= 2 && std::string(argv[1]) == "--check") return runIntegrityCheck(DATA_DIR);

    int port = 8080;
    if (argc >= 2) port = atoi(argv[1]);
    if (argc >= 3) allowedOrigin = argv[2];
    while (allowedOrigin.size() > 1 && allowedOrigin[allowedOrigin.size() - 1] == '/')
        allowedOrigin.erase(allowedOrigin.size() - 1);
    if (port <= 0 || port > 65535) { printf("Bad port\n"); return 1; }

    mkdir(DATA_DIR.c_str(), 0755);
    if (!store.openAll(DATA_DIR)) { printf("Could not open the data files in '%s'\n", DATA_DIR.c_str()); return 1; }
    loadEverything();

    std::thread worker(workerLoop);
    worker.detach();

    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) { perror("socket"); return 1; }
    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((u16)port);
    if (bind(server, (sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); return 1; }
    if (listen(server, 128) < 0) { perror("listen"); return 1; }
    printf("UNO Arena server on port %d, allowed origin: %s\n", port, allowedOrigin.c_str());
    fflush(stdout);

    while (true) {
        int client = accept(server, nullptr, nullptr);
        if (client < 0) continue;
        try {
            std::thread(handleConnection, client).detach();
        } catch (...) {
            close(client);              // too many threads: drop this connection
        }
    }
    return 0;
}
