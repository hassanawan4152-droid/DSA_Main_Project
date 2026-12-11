// uno_binary_storage.h
// Binary files of UNO Arena: 16-byte header (magic, version, recordCount,
// recordSize), little-endian fixed-size records at 16 + n * recordSize,
// SHA-256, settings table, Huffman blocks and the integrity checker.
#pragma once
#include <fstream>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include "uno_data_structures.h"

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;

// little-endian helpers
inline void putU16(u8* b, int off, u16 v) { for (int i = 0; i < 2; i++) b[off + i] = (u8)((v >> (8 * i)) & 0xFF); }
inline void putU32(u8* b, int off, u32 v) { for (int i = 0; i < 4; i++) b[off + i] = (u8)((v >> (8 * i)) & 0xFF); }
inline void putU64(u8* b, int off, u64 v) { for (int i = 0; i < 8; i++) b[off + i] = (u8)((v >> (8 * i)) & 0xFF); }

inline u16 getU16(const u8* b, int off) { u16 v = 0; for (int i = 1; i >= 0; i--) v = (u16)((v << 8) | b[off + i]); return v; }
inline u32 getU32(const u8* b, int off) { u32 v = 0; for (int i = 3; i >= 0; i--) v = (v << 8) | b[off + i]; return v; }
inline u64 getU64(const u8* b, int off) { u64 v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | b[off + i]; return v; }

// time
inline u64 nowMs() {
    return (u64)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
inline u64 nowSec() { return nowMs() / 1000; }

// random bytes
inline void randomBytes(u8* out, int n) {
    std::ifstream f("/dev/urandom", std::ios::binary);
    if (f) {
        f.read((char*)out, n);
        if (f.gcount() == n) return;
    }
    for (int i = 0; i < n; i++) out[i] = (u8)(rand() & 0xFF);   // fallback only
}

inline std::string toHex(const u8* b, int n) {
    const char* digits = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < n; i++) { s += digits[b[i] >> 4]; s += digits[b[i] & 15]; }
    return s;
}

// SHA-256
// Standard SHA-256 (FIPS 180-4). Used for salt + password. Not a course
// data structure, just a utility.
inline u32 shaRotr(u32 x, int n) { return (x >> n) | (x << (32 - n)); }

inline void sha256(const u8* msg, u64 len, u8 out[32]) {
    static const u32 K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
    u32 h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };

    u64 total = ((len + 9 + 63) / 64) * 64;          // padded length
    u8* buf = new u8[total];
    memset(buf, 0, total);
    if (len > 0) memcpy(buf, msg, len);
    buf[len] = 0x80;
    u64 bits = len * 8;
    for (int i = 0; i < 8; i++) buf[total - 1 - i] = (u8)((bits >> (8 * i)) & 0xFF);

    for (u64 chunk = 0; chunk < total; chunk += 64) {
        u32 w[64];
        for (int i = 0; i < 16; i++) {
            const u8* p = buf + chunk + i * 4;
            w[i] = ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
        }
        for (int i = 16; i < 64; i++) {
            u32 s0 = shaRotr(w[i - 15], 7) ^ shaRotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            u32 s1 = shaRotr(w[i - 2], 17) ^ shaRotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            u32 S1 = shaRotr(e, 6) ^ shaRotr(e, 11) ^ shaRotr(e, 25);
            u32 ch = (e & f) ^ (~e & g);
            u32 t1 = hh + S1 + ch + K[i] + w[i];
            u32 S0 = shaRotr(a, 2) ^ shaRotr(a, 13) ^ shaRotr(a, 22);
            u32 mj = (a & b) ^ (a & c) ^ (b & c);
            u32 t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    delete[] buf;
    for (int i = 0; i < 8; i++) {
        out[i * 4]     = (u8)(h[i] >> 24);
        out[i * 4 + 1] = (u8)(h[i] >> 16);
        out[i * 4 + 2] = (u8)(h[i] >> 8);
        out[i * 4 + 3] = (u8)(h[i]);
    }
}

// BinFile
// One open binary file with the 16-byte header.
class BinFile {
public:
    std::fstream f;
    std::string  path;
    char magic[4];
    u32  recordCount;
    u32  recordSize;     // 0 = variable-length blocks (replays.huf)

    BinFile() : recordCount(0), recordSize(0) { memset(magic, 0, 4); }

    // Open the file; create it with a fresh header if it does not exist.
    bool open(const std::string& filePath, const char* mg, u32 recSize) {
        path = filePath;
        memcpy(magic, mg, 4);
        recordSize = recSize;
        recordCount = 0;

        f.open(path, std::ios::in | std::ios::out | std::ios::binary);
        if (!f.is_open()) {
            std::ofstream create(path, std::ios::binary);
            if (!create) { printf("Cannot create %s\n", path.c_str()); return false; }
            u8 h[16];
            memset(h, 0, 16);
            memcpy(h, mg, 4);
            putU32(h, 4, 1);          // version
            putU32(h, 8, 0);          // recordCount
            putU32(h, 12, recSize);   // recordSize
            create.write((const char*)h, 16);
            create.close();
            f.open(path, std::ios::in | std::ios::out | std::ios::binary);
            if (!f.is_open()) { printf("Cannot open %s\n", path.c_str()); return false; }
        }
        u8 h[16];
        f.clear();
        f.seekg(0, std::ios::beg);
        f.read((char*)h, 16);
        if (f.gcount() != 16 || memcmp(h, mg, 4) != 0) {
            printf("Bad header in %s\n", path.c_str());
            return false;
        }
        if (getU32(h, 4) != 1 || getU32(h, 12) != recSize) {
            printf("Wrong version or record size in %s\n", path.c_str());
            return false;
        }
        recordCount = getU32(h, 8);
        return true;
    }

    void writeCount() {
        u8 b[4];
        putU32(b, 0, recordCount);
        f.clear();
        f.seekp(8, std::ios::beg);
        f.write((const char*)b, 4);
        f.flush();
    }

    bool readRecord(u32 n, u8* buf) {
        if (n >= recordCount) return false;
        f.clear();
        f.seekg((std::streamoff)(16 + (u64)n * recordSize), std::ios::beg);
        f.read((char*)buf, recordSize);
        return f.gcount() == (std::streamsize)recordSize;
    }

    bool writeRecord(u32 n, const u8* buf) {
        f.clear();
        f.seekp((std::streamoff)(16 + (u64)n * recordSize), std::ios::beg);
        f.write((const char*)buf, recordSize);
        f.flush();
        return (bool)f;
    }

    // Add one record at the end; returns its record number.
    u32 appendRecord(const u8* buf) {
        u32 n = recordCount;
        writeRecord(n, buf);
        recordCount++;
        writeCount();
        return n;
    }

    // Variable-length block at the end of the file (replays.huf). Returns its offset.
    u64 appendBytes(const u8* buf, u32 len) {
        f.clear();
        f.seekp(0, std::ios::end);
        u64 offset = (u64)f.tellp();
        f.write((const char*)buf, len);
        f.flush();
        recordCount++;
        writeCount();
        return offset;
    }

    bool readBytes(u64 offset, u32 len, u8* buf) {
        f.clear();
        f.seekg((std::streamoff)offset, std::ios::beg);
        f.read((char*)buf, len);
        return f.gcount() == (std::streamsize)len;
    }

    u64 fileSize() {
        f.clear();
        f.seekg(0, std::ios::end);
        return (u64)f.tellg();
    }
};

// records
const int USER_SIZE   = 112;
const int FRIEND_SIZE = 16;
const int GAME_SIZE   = 64;
const int EVENT_SIZE  = 28;
const int IDX_SIZE    = 16;
const int CONFIG_SIZE = 8;
const int BANNED_SIZE = 24;

const u8 FLAG_ADMIN  = 1;   // bit0
const u8 FLAG_BANNED = 2;   // bit1
const u8 FLAG_BOT    = 4;   // bit2 (test-mode bots)

// users.bin : 112 bytes
struct UserRecord {
    u32  userId;
    char username[24];
    u8   salt[16];
    u8   passHash[32];
    int  score;
    u32  wins;
    u32  games;
    u64  createdAt;
    u64  limitWindowStart;
    u16  limitCount;
    u8   flags;
};

inline void packUser(const UserRecord& u, u8* b) {
    memset(b, 0, USER_SIZE);
    putU32(b, 0, u.userId);
    memcpy(b + 4, u.username, 24);
    memcpy(b + 28, u.salt, 16);
    memcpy(b + 44, u.passHash, 32);
    putU32(b, 76, (u32)u.score);
    putU32(b, 80, u.wins);
    putU32(b, 84, u.games);
    putU64(b, 88, u.createdAt);
    putU64(b, 96, u.limitWindowStart);
    putU16(b, 104, u.limitCount);
    b[106] = u.flags;               // 107..111 = padding
}

inline void unpackUser(const u8* b, UserRecord& u) {
    u.userId = getU32(b, 0);
    memcpy(u.username, b + 4, 24);
    u.username[23] = 0;
    memcpy(u.salt, b + 28, 16);
    memcpy(u.passHash, b + 44, 32);
    u.score = (int)getU32(b, 76);
    u.wins = getU32(b, 80);
    u.games = getU32(b, 84);
    u.createdAt = getU64(b, 88);
    u.limitWindowStart = getU64(b, 96);
    u.limitCount = getU16(b, 104);
    u.flags = b[106];
}

// games.bin : 64 bytes
struct GameRecord {
    u32  gameId;
    char roomName[24];
    u64  startTime;
    u64  endTime;
    u32  winnerId;
    u8   players;
    u32  eventCount;
    u32  rawBytes;
    u32  compBytes;
};

inline void packGame(const GameRecord& g, u8* b) {
    memset(b, 0, GAME_SIZE);
    putU32(b, 0, g.gameId);
    memcpy(b + 4, g.roomName, 24);
    putU64(b, 28, g.startTime);
    putU64(b, 36, g.endTime);
    putU32(b, 44, g.winnerId);
    b[48] = g.players;              // 49..51 = padding
    putU32(b, 52, g.eventCount);
    putU32(b, 56, g.rawBytes);
    putU32(b, 60, g.compBytes);
}

inline void unpackGame(const u8* b, GameRecord& g) {
    g.gameId = getU32(b, 0);
    memcpy(g.roomName, b + 4, 24);
    g.roomName[23] = 0;
    g.startTime = getU64(b, 28);
    g.endTime = getU64(b, 36);
    g.winnerId = getU32(b, 44);
    g.players = b[48];
    g.eventCount = getU32(b, 52);
    g.rawBytes = getU32(b, 56);
    g.compBytes = getU32(b, 60);
}

// events.log : 28 bytes, append-only
struct EventRecord {
    u64 seq;
    u64 timeMs;
    u32 gameId;
    u32 playerId;
    u8  action;
    u8  card;
    u8  arg;
};

inline void packEvent(const EventRecord& e, u8* b) {
    memset(b, 0, EVENT_SIZE);
    putU64(b, 0, e.seq);
    putU64(b, 8, e.timeMs);
    putU32(b, 16, e.gameId);
    putU32(b, 20, e.playerId);
    b[24] = e.action;
    b[25] = e.card;
    b[26] = e.arg;                  // 27 = padding
}

inline void unpackEvent(const u8* b, EventRecord& e) {
    e.seq = getU64(b, 0);
    e.timeMs = getU64(b, 8);
    e.gameId = getU32(b, 16);
    e.playerId = getU32(b, 20);
    e.action = b[24];
    e.card = b[25];
    e.arg = b[26];
}

// friends.bin (16), replays.idx (16), config.bin (8), banned.bin (24)
inline void packFriend(u32 a, u32 b2, u64 createdAt, u8* b) {
    memset(b, 0, FRIEND_SIZE);
    putU32(b, 0, a); putU32(b, 4, b2); putU64(b, 8, createdAt);
}
inline void packIdx(u32 gameId, u64 offset, u32 compLen, u8* b) {
    memset(b, 0, IDX_SIZE);
    putU32(b, 0, gameId); putU64(b, 4, offset); putU32(b, 12, compLen);
}
inline void packConfig(u16 id, int value, u8* b) {
    memset(b, 0, CONFIG_SIZE);
    putU16(b, 0, id); putU32(b, 4, (u32)value);
}
inline void packBanned(const std::string& name, u8* b) {
    memset(b, 0, BANNED_SIZE);
    for (int i = 0; i < (int)name.size() && i < 23; i++) b[i] = (u8)name[i];
}

// settings
// Index = settingId (1..9). Index 0 is unused.
const int SETTING_COUNT = 9;
const int S_LIMIT_X = 1, S_LIMIT_Y = 2, S_HAND = 3, S_TURN_TIMER = 4, S_MAX_PLAYERS = 5,
          S_UNO_PENALTY = 6, S_POLL_MS = 7, S_SESSION_TTL = 8, S_APP_LOCK = 9;

static const char* SETTING_NAMES[10] = { "", "limitX", "limitYSeconds", "startingHandSize",
    "turnTimerSeconds", "maxPlayersPerRoom", "unoPenaltyCards", "pollIntervalMs",
    "sessionTTLMinutes", "appLock" };
static const int SETTING_DEFAULT[10] = { 0, 10, 60, 7, 30, 4, 2, 1500, 120, 0 };
static const int SETTING_MIN[10]     = { 0, 1, 1, 1, 5, 2, 0, 300, 1, 0 };
static const int SETTING_MAX[10]     = { 0, 1000, 86400, 10, 600, 10, 10, 10000, 10080, 2 };
// startingHandSize max 10 and maxPlayersPerRoom max 10 -> at most 100 of the 108 cards are dealt.

// all files
struct Storage {
    BinFile users, friends, games, events, idx, config, banned, huf;

    bool openAll(const std::string& dir) {
        return users.open(dir + "/users.bin", "UNOA", USER_SIZE)
            && friends.open(dir + "/friends.bin", "UNOF", FRIEND_SIZE)
            && games.open(dir + "/games.bin", "UNOG", GAME_SIZE)
            && events.open(dir + "/events.log", "UNOL", EVENT_SIZE)
            && idx.open(dir + "/replays.idx", "UNOI", IDX_SIZE)
            && config.open(dir + "/config.bin", "UNOC", CONFIG_SIZE)
            && banned.open(dir + "/banned.bin", "UNOB", BANNED_SIZE)
            && huf.open(dir + "/replays.huf", "UNOH", 0);
    }
};

// Huffman block in replays.huf
// gameId u32 | rawLen u32 | symCount u16 | symCount x (u8 symbol, u32 freq) | bitLen u32 | data
inline u64 writeReplayBlock(BinFile& huf, u32 gameId, u32 rawLen, HuffmanBlock& hb, u32& blockLen) {
    u32 dataBytes = (hb.bitLen + 7) / 8;
    blockLen = 4 + 4 + 2 + 5 * (u32)hb.symCount + 4 + dataBytes;
    u8* buf = new u8[blockLen];
    memset(buf, 0, blockLen);
    int p = 0;
    putU32(buf, p, gameId); p += 4;
    putU32(buf, p, rawLen); p += 4;
    putU16(buf, p, (u16)hb.symCount); p += 2;
    for (int i = 0; i < hb.symCount; i++) {
        buf[p] = hb.symbols[i];
        putU32(buf, p + 1, hb.freqs[i]);
        p += 5;
    }
    putU32(buf, p, hb.bitLen); p += 4;
    for (u32 i = 0; i < dataBytes && (int)i < hb.data.size(); i++) buf[p + i] = hb.data.get(i);
    u64 offset = huf.appendBytes(buf, blockLen);
    delete[] buf;
    return offset;
}

inline bool readReplayBlock(BinFile& huf, u64 offset, u32 len, u32& gameId, u32& rawLen, HuffmanBlock& hb) {
    if (len < 14 || offset + len > huf.fileSize()) return false;
    u8* buf = new u8[len];
    bool ok = huf.readBytes(offset, len, buf);
    if (ok) {
        int p = 0;
        gameId = getU32(buf, p); p += 4;
        rawLen = getU32(buf, p); p += 4;
        hb.symCount = getU16(buf, p); p += 2;
        if (hb.symCount > 256 || (u32)(p + 5 * hb.symCount + 4) > len) ok = false;
        if (ok) {
            for (int i = 0; i < hb.symCount; i++) {
                hb.symbols[i] = buf[p];
                hb.freqs[i] = getU32(buf, p + 1);
                p += 5;
            }
            hb.bitLen = getU32(buf, p); p += 4;
            u32 dataBytes = (hb.bitLen + 7) / 8;
            if ((u32)p + dataBytes > len) ok = false;
            else {
                hb.data.clear();
                for (u32 i = 0; i < dataBytes; i++) hb.data.pushBack(buf[p + i]);
            }
        }
    }
    delete[] buf;
    return ok;
}

// integrity check
// Run with:  ./uno_server --check   (best when the server is stopped)
inline bool checkHeader(const std::string& path, const char* mg, u32 recSize, u32& count, u64& size) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { printf("  [FAIL] %s is missing\n", path.c_str()); return false; }
    u8 h[16];
    in.read((char*)h, 16);
    if (in.gcount() != 16 || memcmp(h, mg, 4) != 0) { printf("  [FAIL] %s bad magic\n", path.c_str()); return false; }
    if (getU32(h, 4) != 1) { printf("  [FAIL] %s bad version\n", path.c_str()); return false; }
    if (getU32(h, 12) != recSize) { printf("  [FAIL] %s bad record size\n", path.c_str()); return false; }
    count = getU32(h, 8);
    in.seekg(0, std::ios::end);
    size = (u64)in.tellg();
    if (recSize > 0 && size != 16 + (u64)count * recSize) {
        printf("  [FAIL] %s size %llu does not match %u records\n", path.c_str(), size, count);
        return false;
    }
    printf("  [ OK ] %s  (%u records)\n", path.c_str(), count);
    return true;
}

inline int runIntegrityCheck(const std::string& dir) {
    printf("UNO Arena integrity check of '%s'\n", dir.c_str());
    bool ok = true;
    u32 c; u64 s;
    u32 userCount = 0, gameCount = 0, idxCount = 0;
    ok = checkHeader(dir + "/users.bin", "UNOA", USER_SIZE, userCount, s) && ok;
    ok = checkHeader(dir + "/friends.bin", "UNOF", FRIEND_SIZE, c, s) && ok;
    ok = checkHeader(dir + "/games.bin", "UNOG", GAME_SIZE, gameCount, s) && ok;
    ok = checkHeader(dir + "/events.log", "UNOL", EVENT_SIZE, c, s) && ok;
    ok = checkHeader(dir + "/replays.idx", "UNOI", IDX_SIZE, idxCount, s) && ok;
    ok = checkHeader(dir + "/config.bin", "UNOC", CONFIG_SIZE, c, s) && ok;
    ok = checkHeader(dir + "/banned.bin", "UNOB", BANNED_SIZE, c, s) && ok;
    ok = checkHeader(dir + "/replays.huf", "UNOH", 0, c, s) && ok;
    if (!ok) { printf("RESULT: FAILED (fix headers first)\n"); return 1; }

    Storage st;
    if (!st.openAll(dir)) { printf("RESULT: FAILED (cannot open files)\n"); return 1; }

    // users: userId must equal the record number
    for (u32 i = 0; i < userCount; i++) {
        u8 b[USER_SIZE]; UserRecord u;
        st.users.readRecord(i, b); unpackUser(b, u);
        if (u.userId != i) { printf("  [FAIL] users.bin record %u has userId %u\n", i, u.userId); ok = false; }
    }
    // events.log: sequence numbers must grow
    u64 lastSeq = 0;
    for (u32 i = 0; i < st.events.recordCount; i++) {
        u8 b[EVENT_SIZE]; EventRecord e;
        st.events.readRecord(i, b); unpackEvent(b, e);
        if (e.seq <= lastSeq) { printf("  [FAIL] events.log seq not increasing at %u\n", i); ok = false; break; }
        lastSeq = e.seq;
    }
    // games + index + Huffman blocks
    if (gameCount != idxCount) { printf("  [FAIL] games.bin has %u, replays.idx has %u\n", gameCount, idxCount); ok = false; }
    for (u32 i = 0; i < gameCount && i < idxCount; i++) {
        u8 gb[GAME_SIZE], ib[IDX_SIZE]; GameRecord g;
        st.games.readRecord(i, gb); unpackGame(gb, g);
        st.idx.readRecord(i, ib);
        u64 offset = getU64(ib, 4);
        u32 len = getU32(ib, 12);
        u32 gid = 0, rawLen = 0;
        HuffmanBlock hb;
        DynArray<u8> raw;
        if (g.gameId != i || getU32(ib, 0) != i) { printf("  [FAIL] game %u: id mismatch\n", i); ok = false; continue; }
        if (!readReplayBlock(st.huf, offset, len, gid, rawLen, hb) || gid != i) {
            printf("  [FAIL] game %u: bad block in replays.huf\n", i); ok = false; continue;
        }
        if (!Huffman::decode(hb, rawLen, raw) || (u32)raw.size() != rawLen || rawLen != g.rawBytes
            || rawLen != g.eventCount * (u32)EVENT_SIZE) {
            printf("  [FAIL] game %u: Huffman decode does not match games.bin\n", i); ok = false;
        }
    }
    printf(ok ? "RESULT: ALL FILES OK\n" : "RESULT: FAILED\n");
    return ok ? 0 : 1;
}
