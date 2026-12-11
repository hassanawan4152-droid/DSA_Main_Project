// uno_game_rules.h
// Cards, rooms and the rules of plain UNO (one round, no stacking, no jump-in).
// Drawing ends the turn. Wild Draw Four needs no challenge.
// Reverse with two players acts as Skip. Missing UNO costs unoPenaltyCards.
// Card ids: colour c uses c*25..c*25+24 (one 0, two of 1-9, Skip, Reverse,
// Draw Two); 100-103 Wild, 104-107 Wild Draw Four.
#pragma once
#include <string>
#include "uno_data_structures.h"
#include "uno_binary_storage.h"

const int RED = 0, YELLOW = 1, GREEN = 2, BLUE = 3, WILD_COLOR = 4;
const int FACE_SKIP = 10, FACE_REVERSE = 11, FACE_DRAW2 = 12, FACE_WILD = 13, FACE_WILD4 = 14;

// event action codes (same as events.log)
const int ACT_START = 1, ACT_PLAY = 2, ACT_DRAW = 3, ACT_UNO = 4,
          ACT_TIMEOUT = 5, ACT_EMOTE = 6, ACT_END = 7;
const int NO_CARD = 255;
const int DECK_SIZE = 108;

inline int cardColor(int id) {
    if (id >= 100) return WILD_COLOR;
    return id / 25;
}

inline int cardFace(int id) {
    if (id >= 104) return FACE_WILD4;
    if (id >= 100) return FACE_WILD;
    int k = id % 25;
    if (k == 0) return 0;
    if (k <= 18) return (k + 1) / 2;     // 1,2 -> 1   3,4 -> 2 ... 17,18 -> 9
    if (k <= 20) return FACE_SKIP;
    if (k <= 22) return FACE_REVERSE;
    return FACE_DRAW2;
}

inline int cardPoints(int id) {
    int f = cardFace(id);
    if (f <= 9) return f;
    if (f <= FACE_DRAW2) return 20;
    return 50;
}

// position in the 5 x 13 "cards seen" matrix
inline int matrixRow(int id) { return cardColor(id); }
inline int matrixCol(int id) {
    int f = cardFace(id);
    if (f == FACE_WILD) return 0;
    if (f == FACE_WILD4) return 1;
    return f;
}

// room model
struct RoomEvent {
    int seq;          // room-local sequence (used by polling ?since=)
    u64 timeMs;
    int playerId;
    int action;
    int card;         // 0..107 or NO_CARD
    int arg;          // play: chosen colour | draw: 1 = UNO penalty | emote: emote id
};

struct Player {
    int userId;
    std::string name;
    DynArray<int> hand;
    bool saidUno;
    bool isBot;
    Player() : userId(-1), saidUno(false), isBot(false) {}
};

struct Room {
    int id;
    std::string name;
    int hostId;
    bool playing;
    u64 startTime;        // unix seconds
    int turnNo;           // grows on every turn change (old timers are ignored)
    int currentColor;     // colour to match (0..3)
    u64 turnDeadlineMs;
    u64 lastActionMs;
    int nextSeq;
    std::string lastWinnerName;

    DynArray<Player*>    players;     // join order
    DynArray<int>        drawPile;    // top = last item
    Stack<int>           discard;     // top = card to match
    CardMatrix           seen;
    TurnRing             ring;
    DynArray<RoomEvent*> log;         // events of the current game (and emotes)

    Room() : id(0), hostId(-1), playing(false), startTime(0), turnNo(0), currentColor(0),
             turnDeadlineMs(0), lastActionMs(0), nextSeq(0) {}

    ~Room() {
        for (int i = 0; i < players.size(); i++) delete players.get(i);
        for (int i = 0; i < log.size(); i++) delete log.get(i);
    }

    Room(const Room&) = delete;
    Room& operator=(const Room&) = delete;
};

// helpers
// Fisher-Yates shuffle, O(n)
inline void shuffleCards(DynArray<int>& cards) {
    for (int i = cards.size() - 1; i > 0; i--) {
        int j = rand() % (i + 1);
        int t = cards.get(i);
        cards.set(i, cards.get(j));
        cards.set(j, t);
    }
}

inline Player* findPlayer(Room& room, int userId) {
    for (int i = 0; i < room.players.size(); i++)
        if (room.players.get(i)->userId == userId) return room.players.get(i);
    return nullptr;
}

inline int findCardInHand(Player& p, int card) {
    for (int i = 0; i < p.hand.size(); i++)
        if (p.hand.get(i) == card) return i;
    return -1;
}

inline void addEvent(Room& room, int playerId, int action, int card, int arg) {
    RoomEvent* e = new RoomEvent;
    room.nextSeq++;
    e->seq = room.nextSeq;
    e->timeMs = nowMs();
    e->playerId = playerId;
    e->action = action;
    e->card = card;
    e->arg = arg;
    room.log.pushBack(e);
    room.lastActionMs = e->timeMs;
}

inline void clearLog(Room& room) {
    for (int i = 0; i < room.log.size(); i++) delete room.log.get(i);
    room.log.clear();
}

inline int handPoints(Player& p) {
    int sum = 0;
    for (int i = 0; i < p.hand.size(); i++) sum += cardPoints(p.hand.get(i));
    return sum;
}

// Draw pile empty: keep the top of the discard pile, move the rest back and shuffle.
inline void refillDrawPile(Room& room) {
    if (room.discard.size() <= 1) return;
    int top = room.discard.pop();
    while (!room.discard.isEmpty()) room.drawPile.pushBack(room.discard.pop());
    shuffleCards(room.drawPile);
    room.discard.push(top);
}

// Give one card to p. false if there is no card left anywhere.
inline bool drawOneCard(Room& room, Player& p, int& cardOut) {
    if (room.drawPile.isEmpty()) refillDrawPile(room);
    if (room.drawPile.isEmpty()) return false;
    cardOut = room.drawPile.popBack();
    p.hand.pushBack(cardOut);
    p.saidUno = false;            // after drawing you must call UNO again
    return true;
}

inline bool canPlay(Room& room, int card) {
    if (room.discard.isEmpty()) return false;
    int c = cardColor(card);
    if (c == WILD_COLOR) return true;
    if (c == room.currentColor) return true;
    return cardFace(room.discard.peek()) == cardFace(card);
}

inline void advanceTurn(Room& room, int steps) {
    for (int i = 0; i < steps; i++) room.ring.advance();
    room.turnNo++;
}

// start a game
inline void startGame(Room& room, int handSize) {
    room.drawPile.clear();
    room.discard.clear();
    room.seen.reset();
    room.ring.clear();
    clearLog(room);

    for (int i = 0; i < DECK_SIZE; i++) room.drawPile.pushBack(i);
    shuffleCards(room.drawPile);

    for (int i = 0; i < room.players.size(); i++) {
        room.players.get(i)->hand.clear();
        room.players.get(i)->saidUno = false;
    }
    for (int r = 0; r < handSize; r++)
        for (int i = 0; i < room.players.size(); i++)
            room.players.get(i)->hand.pushBack(room.drawPile.popBack());

    // The first card must be a number card: move the nearest one to the top.
    int n = room.drawPile.size();
    for (int i = n - 1; i >= 0; i--) {
        if (cardFace(room.drawPile.get(i)) <= 9) {
            int t = room.drawPile.get(i);
            room.drawPile.set(i, room.drawPile.get(n - 1));
            room.drawPile.set(n - 1, t);
            break;
        }
    }
    int starter = room.drawPile.popBack();
    room.discard.push(starter);
    room.seen.add(matrixRow(starter), matrixCol(starter));
    room.currentColor = cardColor(starter);
    if (room.currentColor == WILD_COLOR) room.currentColor = rand() % 4;   // almost never happens

    for (int i = 0; i < room.players.size(); i++) room.ring.addPlayer(room.players.get(i)->userId);
    room.ring.setCurrent(room.players.get(0)->userId);

    room.playing = true;
    room.startTime = nowSec();
    room.turnNo++;
    room.lastWinnerName = "";
    addEvent(room, room.hostId, ACT_START, starter, room.currentColor);
}

// play a card
// Returns -1 on error (message in err), 0 = ok, 1 = this player has won.
inline int playCard(Room& room, Player& p, int card, int chosenColor, int unoPenalty, std::string& err) {
    int index = findCardInHand(p, card);
    if (index < 0) { err = "You do not have that card"; return -1; }
    if (!canPlay(room, card)) { err = "That card does not match the colour or the symbol"; return -1; }
    bool wild = cardColor(card) == WILD_COLOR;
    if (wild && (chosenColor < 0 || chosenColor > 3)) { err = "Choose a colour for the wild card"; return -1; }

    p.hand.removeAt(index);
    room.discard.push(card);
    room.seen.add(matrixRow(card), matrixCol(card));
    room.currentColor = wild ? chosenColor : cardColor(card);
    addEvent(room, p.userId, ACT_PLAY, card, room.currentColor);

    // forgot to say UNO?
    if (p.hand.size() == 1 && !p.saidUno) {
        for (int k = 0; k < unoPenalty; k++) {
            int c;
            if (drawOneCard(room, p, c)) addEvent(room, p.userId, ACT_DRAW, c, 1);
        }
    }

    int face = cardFace(card);
    int n = room.ring.size();
    if (face == FACE_SKIP) {
        advanceTurn(room, 2);
    } else if (face == FACE_REVERSE) {
        room.ring.reverseDirection();
        advanceTurn(room, n == 2 ? 2 : 1);
    } else if (face == FACE_DRAW2 || face == FACE_WILD4) {
        Player* victim = findPlayer(room, room.ring.peekNext());
        int amount = (face == FACE_DRAW2) ? 2 : 4;
        if (victim != nullptr) {
            for (int k = 0; k < amount; k++) {
                int c;
                if (drawOneCard(room, *victim, c)) addEvent(room, victim->userId, ACT_DRAW, c, 0);
            }
        }
        advanceTurn(room, 2);
    } else {
        advanceTurn(room, 1);
    }
    return p.hand.size() == 0 ? 1 : 0;
}

// Draw one card and pass the turn (action = ACT_DRAW or ACT_TIMEOUT).
inline void drawAndPass(Room& room, Player& p, int action) {
    int c;
    if (drawOneCard(room, p, c)) addEvent(room, p.userId, action, c, 0);
    else addEvent(room, p.userId, action, NO_CARD, 0);
    advanceTurn(room, 1);
}

// A player leaves a running game: cards go back to the draw pile.
inline void removeFromGame(Room& room, int userId) {
    Player* p = findPlayer(room, userId);
    if (p == nullptr) return;
    bool wasCurrent = room.ring.current() == userId;
    for (int i = 0; i < p->hand.size(); i++) room.drawPile.pushBack(p->hand.get(i));
    p->hand.clear();
    shuffleCards(room.drawPile);
    room.ring.removePlayer(userId);      // the ring moves 'current' by itself
    if (wasCurrent) room.turnNo++;
}

// Remove the Player object from the room list (waiting room or after removeFromGame).
inline void removePlayerRecord(Room& room, int userId) {
    for (int i = 0; i < room.players.size(); i++) {
        if (room.players.get(i)->userId == userId) {
            delete room.players.get(i);
            room.players.removeAt(i);
            return;
        }
    }
}

// test-mode bot
// Picks the first legal card (or -1 = draw). chosenColor = most common colour in hand.
inline int botChooseCard(Room& room, Player& p, int& chosenColor) {
    int countColor[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < p.hand.size(); i++) {
        int c = cardColor(p.hand.get(i));
        if (c < 4) countColor[c]++;
    }
    chosenColor = 0;
    for (int c = 1; c < 4; c++) if (countColor[c] > countColor[chosenColor]) chosenColor = c;
    for (int i = 0; i < p.hand.size(); i++)
        if (canPlay(room, p.hand.get(i))) return p.hand.get(i);
    return -1;
}
