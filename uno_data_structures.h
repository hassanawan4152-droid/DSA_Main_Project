// uno_data_structures.h
// The 15 hand-written data structures of UNO Arena.
#pragma once
#include <string>
#include <cstdlib>   // rand()

// 1. DYNAMIC ARRAY  (deck / draw pile, player hands, room list, users)
template <typename T>
class DynArray {
private:
    T*  data;
    int count;      // items in use
    int capacity;   // size of the allocated array

    // Make the array bigger: new array of double size (4 if it was 0),
    // copy the old items, delete[] the old array.
    void grow() {
        // TODO
    }

public:
    DynArray() : data(nullptr), count(0), capacity(0) {}

    ~DynArray() {
        // TODO: free the memory
    }

    DynArray(const DynArray&) = delete;
    DynArray& operator=(const DynArray&) = delete;

    // Add at the end. Amortised O(1).
    void pushBack(const T& value) {
        // TODO
    }

    // Item at index (0 .. size()-1). O(1).
    T& get(int index) {
        // TODO: return the item at index
        static T placeholder{};
        return placeholder;
    }

    // Overwrite the item at index. O(1).
    void set(int index, const T& value) {
        // TODO
    }

    // Remove the item at index and shift the rest one step left. O(n).
    void removeAt(int index) {
        // TODO
    }

    // Remove and return the LAST item. O(1). Only called when not empty.
    T popBack() {
        // TODO
        return T{};
    }

    int size() {
        // TODO
        return 0;
    }

    bool isEmpty() {
        // TODO
        return true;
    }

    // Remove all items (you may keep the memory).
    void clear() {
        // TODO
    }
};

// 1b. 2D ARRAY: 5 x 13 "cards seen" matrix shown on the game screen
//      row = colour (0 R, 1 Y, 2 G, 3 B, 4 wild)
//      col = face 0..9, 10 Skip, 11 Reverse, 12 Draw Two
//      (wild row: col 0 = Wild, col 1 = Wild Draw Four)
class CardMatrix {
private:
    int cells[5][13];

public:
    CardMatrix() { reset(); }

    // Set every cell to 0.
    void reset() {
        // TODO
    }

    // Add 1 to cells[row][col]. O(1).
    void add(int row, int col) {
        // TODO
    }

    int get(int row, int col) {
        // TODO
        return 0;
    }
};

// 2. STACK  (discard pile; also used by DFS)
template <typename T>
class Stack {
private:
    DynArray<T> items;   // the top is the LAST item (you may use your own array instead)

public:
    // Put on top. O(1).
    void push(const T& value) {
        items.pushBack(value);
    }

    // Remove and return the top. Only called when not empty. O(1).
    T pop() {
        return items.popBack();
    }

    // Return the top without removing it. Only called when not empty. O(1).
    T peek() {
        return items.get(items.size() - 1);
    }

    bool isEmpty() {
        return items.isEmpty();
    }

    int size() {
        return items.size();
    }

    void clear() {
        items.clear();
    }
};

// 3. CIRCULAR QUEUE  (request queue of the server; also used by BFS)
//     Fixed size ring buffer: front, rear, count.
template <typename T>
class CircularQueue {
private:
    T*  data;
    int capacity;
    int front;   // index of the first item
    int rear;    // index where the next item goes
    int count;

public:
    explicit CircularQueue(int cap) : data(nullptr), capacity(cap), front(0), rear(0), count(0) {
        data = new T[capacity];
    }

    ~CircularQueue() {
        delete[] data;
    }

    CircularQueue(const CircularQueue&) = delete;
    CircularQueue& operator=(const CircularQueue&) = delete;

    // Add at the rear. Return false if the queue is FULL. O(1).
    // (rear moves with (rear + 1) % capacity)
    bool enqueue(const T& value) {
        if (count == capacity) {
            return false;
        }
        data[rear] = value;
        rear = (rear + 1) % capacity;
        count++;
        return true;
    }

    // Take from the front into 'out'. Return false if EMPTY. O(1).
    bool dequeue(T& out) {
        if (count == 0) {
            return false;
        }
        out = data[front];
        front = (front + 1) % capacity;
        count--;
        return true;
    }

    bool isEmpty() {
        return count == 0;
    }

    bool isFull() {
        return count == capacity;
    }

    int size() {
        return count;
    }
};

// 4. MERGE SORT  (sort hand, sort room list, rank friend suggestions)
//     less(a, b) returns true when a must come BEFORE b.
//     It must be STABLE: when two items are equal, keep their old order
//     (while merging, if !less(right, left) take the LEFT item first).
//     O(n log n), extra space O(n).
template <typename T>
void mergeHelper(T* a, T* tmp, int lo, int mid, int hi, bool (*less)(const T&, const T&)) {
    int i = lo;
    int j = mid + 1;
    int k = lo;
    while (i <= mid && j <= hi) {
        if (!less(a[j], a[i])) {
            tmp[k++] = a[i++];
        } else {
            tmp[k++] = a[j++];
        }
    }
    while (i <= mid) {
        tmp[k++] = a[i++];
    }
    while (j <= hi) {
        tmp[k++] = a[j++];
    }
    for (int x = lo; x <= hi; x++) {
        a[x] = tmp[x];
    }
}

template <typename T>
void mergeSortRec(T* a, T* tmp, int lo, int hi, bool (*less)(const T&, const T&)) {
    if (lo >= hi) {
        return;
    }
    int mid = lo + (hi - lo) / 2;
    mergeSortRec(a, tmp, lo, mid, less);
    mergeSortRec(a, tmp, mid + 1, hi, less);
    mergeHelper(a, tmp, lo, mid, hi, less);
}

template <typename T>
void mergeSort(DynArray<T>& arr, bool (*less)(const T&, const T&)) {
    int n = arr.size();
    if (n < 2) {
        return;
    }
    T* a = new T[n];
    T* tmp = new T[n];
    for (int i = 0; i < n; i++) {
        a[i] = arr.get(i);
    }
    mergeSortRec(a, tmp, 0, n - 1, less);
    for (int i = 0; i < n; i++) {
        arr.set(i, a[i]);
    }
    delete[] a;
    delete[] tmp;
}

// 5. MIN-HEAP  (turn timers: earliest deadline on top; Huffman tree build)
//     less(a, b) = true when a has HIGHER priority (must be nearer the top).
template <typename T>
class MinHeap {
private:
    DynArray<T> items;                     // items.get(0) is the smallest
    bool (*less)(const T&, const T&);

    // Move items[index] up while it is smaller than its parent (index-1)/2.
    void siftUp(int index) {
        while (index > 0) {
            int parent = (index - 1) / 2;
            if (less(items.get(index), items.get(parent))) {
                T temp = items.get(index);
                items.set(index, items.get(parent));
                items.set(parent, temp);
                index = parent;
            } else {
                break;
            }
        }
    }

    // Move items[index] down while a child (2i+1, 2i+2) is smaller.
    void siftDown(int index) {
        int n = items.size();
        while (true) {
            int smallest = index;
            int l = 2 * index + 1;
            int r = 2 * index + 2;
            if (l < n && less(items.get(l), items.get(smallest))) {
                smallest = l;
            }
            if (r < n && less(items.get(r), items.get(smallest))) {
                smallest = r;
            }
            if (smallest == index) {
                break;
            }
            T temp = items.get(index);
            items.set(index, items.get(smallest));
            items.set(smallest, temp);
            index = smallest;
        }
    }

public:
    explicit MinHeap(bool (*lessFn)(const T&, const T&)) : less(lessFn) {}

    // O(log n)
    void insert(const T& value) {
        items.pushBack(value);
        siftUp(items.size() - 1);
    }

    // Copy the smallest item into out, do not remove. false if empty. O(1)
    bool peek(T& out) {
        if (items.isEmpty()) {
            return false;
        }
        out = items.get(0);
        return true;
    }

    // Remove the smallest item into out. false if empty. O(log n)
    // (move last item to index 0, then siftDown(0))
    bool extractMin(T& out) {
        if (items.isEmpty()) {
            return false;
        }
        out = items.get(0);
        T last = items.popBack();
        if (!items.isEmpty()) {
            items.set(0, last);
            siftDown(0);
        }
        return true;
    }

    bool isEmpty() {
        return items.isEmpty();
    }

    int size() {
        return items.size();
    }
};

// 6. CIRCULAR DOUBLY LINKED LIST  (turn order with Reverse and Skip)
struct TurnNode {
    int userId;
    TurnNode* prev;
    TurnNode* next;
};

class TurnRing {
private:
    TurnNode* head;         // the first player that was added
    TurnNode* currentNode;  // whose turn it is now
    int  count;
    bool clockwise;         // true = follow 'next', false = follow 'prev'

    TurnNode* findNode(int userId) {
        if (head == nullptr) {
            return nullptr;
        }
        TurnNode* n = head;
        for (int i = 0; i < count; i++) {
            if (n->userId == userId) {
                return n;
            }
            n = n->next;
        }
        return nullptr;
    }

public:
    TurnRing() : head(nullptr), currentNode(nullptr), count(0), clockwise(true) {}
    ~TurnRing() { clear(); }

    TurnRing(const TurnRing&) = delete;
    TurnRing& operator=(const TurnRing&) = delete;

    // Add a player at the END of the circle (just before head). O(1).
    // If the ring was empty, the new node is head AND current, and points to itself.
    void addPlayer(int userId) {
        TurnNode* node = new TurnNode;
        node->userId = userId;
        if (head == nullptr) {
            node->prev = node;
            node->next = node;
            head = node;
            currentNode = node;
        } else {
            TurnNode* tail = head->prev;
            node->prev = tail;
            node->next = head;
            tail->next = node;
            head->prev = node;
        }
        count++;
    }

    // Unlink and delete the node of this player. Return false if not found.
    // * If it was the CURRENT player, current moves one step in the current direction first.
    // * If it was head, head moves to head->next.
    // * If it was the last node, head = current = nullptr.
    bool removePlayer(int userId) {
        TurnNode* n = findNode(userId);
        if (n == nullptr) {
            return false;
        }
        if (count == 1) {
            delete n;
            head = nullptr;
            currentNode = nullptr;
            count = 0;
            return true;
        }
        if (n == currentNode) {
            currentNode = clockwise ? n->next : n->prev;
        }
        if (n == head) {
            head = head->next;
        }
        n->prev->next = n->next;
        n->next->prev = n->prev;
        delete n;
        count--;
        return true;
    }

    // userId of the current player, -1 if the ring is empty. O(1)
    int current() {
        if (currentNode == nullptr) {
            return -1;
        }
        return currentNode->userId;
    }

    // userId of the player ONE step ahead in the current direction, -1 if empty. O(1)
    int peekNext() {
        if (currentNode == nullptr) {
            return -1;
        }
        return clockwise ? currentNode->next->userId : currentNode->prev->userId;
    }

    // Move current one step in the current direction. O(1)
    void advance() {
        if (currentNode == nullptr) {
            return;
        }
        currentNode = clockwise ? currentNode->next : currentNode->prev;
    }

    // Reverse card: flip the direction flag. O(1)
    void reverseDirection() {
        clockwise = !clockwise;
    }

    bool isClockwise() {
        return clockwise;
    }

    // Make this player the current one. false if not found.
    bool setCurrent(int userId) {
        TurnNode* n = findNode(userId);
        if (n == nullptr) {
            return false;
        }
        currentNode = n;
        return true;
    }

    bool contains(int userId) {
        return findNode(userId) != nullptr;
    }

    int size() {
        return count;
    }

    // Delete every node; head = current = nullptr; count = 0; clockwise = true.
    void clear() {
        if (head != nullptr) {
            head->prev->next = nullptr;
            TurnNode* n = head;
            while (n != nullptr) {
                TurnNode* nxt = n->next;
                delete n;
                n = nxt;
            }
        }
        head = nullptr;
        currentNode = nullptr;
        count = 0;
        clockwise = true;
    }
};

// 8. BST  - player directory keyed by lower-case username
// 7. (tree traversal: inOrder gives the alphabetical directory)
struct BSTNode {
    std::string key;    // lower-case username
    int userId;
    BSTNode* left;
    BSTNode* right;
};

class PlayerBST {
private:
    BSTNode* root;
    int count;
    // Write your own recursive helpers here, for example:
    // insertRec, searchRec, removeRec, findMin, inOrderRec, prefixRec, destroy

public:
    PlayerBST() : root(nullptr), count(0) {}

    ~PlayerBST() {
        // TODO: delete every node (post-order)
    }

    PlayerBST(const PlayerBST&) = delete;
    PlayerBST& operator=(const PlayerBST&) = delete;

    // Add (key, userId). If the key already exists, just update userId.
    // avg O(log n), worst O(n).
    void insert(const std::string& key, int userId) {
        // TODO
    }

    // true and outId = userId when found.
    bool search(const std::string& key, int& outId) {
        // TODO
        return false;
    }

    // Delete the node with this key (leaf / one child / two children). false if not found.
    bool remove(const std::string& key) {
        // TODO
        return false;
    }

    // IN-ORDER traversal (alphabetical order). Put at most 'limit' userIds into out.
    void inOrder(DynArray<int>& out, int limit) {
        // TODO
    }

    // Like inOrder, but only keys that START WITH prefix. At most 'limit' userIds.
    // Tip: you can skip a left subtree when node->key < prefix.
    void prefixSearch(const std::string& prefix, DynArray<int>& out, int limit) {
        // TODO
    }

    int size() {
        // TODO
        return 0;
    }
};

// 9. AVL TREE - leaderboard keyed by (score, userId), with subtree sizes
// 7. (tree traversal: REVERSE in-order gives the top-N)
//
//  Order: "better" = higher score. Same score -> SMALLER userId is better.
//  Every node keeps height and subtreeSize (update them after every
//  insert, delete and rotation). Rotations: LL, RR, LR, RL.
struct AVLNode {
    int score;
    int userId;
    int height;
    int subtreeSize;
    AVLNode* left;
    AVLNode* right;
};

class LeaderboardAVL {
private:
    AVLNode* root;
    // Write your own helpers here, for example:
    // height, sizeOf, update, rotateLeft, rotateRight, balance,
    // insertRec, removeRec, destroy, compareKeys

public:
    LeaderboardAVL() : root(nullptr) {}

    ~LeaderboardAVL() {
        // TODO: delete every node
    }

    LeaderboardAVL(const LeaderboardAVL&) = delete;
    LeaderboardAVL& operator=(const LeaderboardAVL&) = delete;

    // O(log n). The server calls this when a user signs up (score 0)
    // and again (after remove) every time the score changes.
    void insert(int score, int userId) {
        // TODO
    }

    // O(log n). Remove the exact (score, userId) node.
    void remove(int score, int userId) {
        // TODO
    }

    // Rank of (score, userId): 1 = best player. 0 if not in the tree.
    // O(log n) using subtreeSize.
    int rankOf(int score, int userId) {
        // TODO
        return 0;
    }

    // Best n players, best first (reverse in-order, stop after n). O(log n + n)
    void topN(int n, DynArray<int>& outUserIds) {
        // TODO
    }

    int size() {
        // TODO: root's subtreeSize (0 if empty)
        return 0;
    }
};

// 10. HASH TABLE  (username -> userId, banned names, token -> session)
//      Separate chaining, FNV-1a hash, start with 64 buckets,
//      rehash to double size when count > 0.75 * bucketCount.
template <typename V>
struct HashEntry {
    std::string key;
    V value;
    HashEntry* next;
};

template <typename V>
class HashTable {
private:
    HashEntry<V>** buckets;
    int bucketCount;
    int count;

    // FNV-1a 32 bit: h = 2166136261; for each byte b: h = h XOR b; h = h * 16777619
    unsigned int fnv1a(const std::string& key) {
        // TODO
        return 0;
    }

    // Make a new bucket array of double size and move every entry into it.
    void rehash() {
        // TODO
    }

public:
    HashTable() : buckets(nullptr), bucketCount(64), count(0) {
        // TODO: allocate 'bucketCount' buckets and set all of them to nullptr
    }

    ~HashTable() {
        // TODO: delete every entry and the bucket array
    }

    HashTable(const HashTable&) = delete;
    HashTable& operator=(const HashTable&) = delete;

    // Insert, or update the value if the key exists. avg O(1)
    void put(const std::string& key, const V& value) {
        // TODO
    }

    // true and out = value if the key exists.
    bool get(const std::string& key, V& out) {
        // TODO
        return false;
    }

    // Delete the key. false if not found.
    bool remove(const std::string& key) {
        // TODO
        return false;
    }

    bool contains(const std::string& key) {
        // TODO
        return false;
    }

    int size() {
        // TODO
        return 0;
    }

    // Push every key into out (used to delete expired sessions).
    void collectKeys(DynArray<std::string>& out) {
        // TODO
    }
};

// 11 + 12. FRIEND GRAPH (adjacency lists) with BFS and DFS
struct Suggestion {
    int userId;
    int mutual;     // how many of my friends are also friends of this user
};

class FriendGraph {
private:
    DynArray<DynArray<int>*> adj;   // adj.get(u) = list of friends of user u

    bool validId(int id) {
        return id >= 0 && id < adj.size();
    }

public:
    ~FriendGraph() {
        for (int i = 0; i < adj.size(); i++) {
            delete adj.get(i);
        }
    }

    // Make sure adj has a (maybe empty) list for every id 0..userId.
    void ensureUser(int userId) {
        if (userId < 0) {
            return;
        }
        while (adj.size() <= userId) {
            adj.pushBack(new DynArray<int>());
        }
    }

    // Undirected edge. false if a == b, an id is invalid, or they are already friends.
    bool addEdge(int a, int b) {
        if (a == b || !validId(a) || !validId(b)) {
            return false;
        }
        if (hasEdge(a, b)) {
            return false;
        }
        adj.get(a)->pushBack(b);
        adj.get(b)->pushBack(a);
        return true;
    }

    bool hasEdge(int a, int b) {
        if (!validId(a) || !validId(b)) {
            return false;
        }
        DynArray<int>* list = adj.get(a);
        for (int i = 0; i < list->size(); i++) {
            if (list->get(i) == b) {
                return true;
            }
        }
        return false;
    }

    // Copy the friend list of u into out.
    void neighbors(int u, DynArray<int>& out) {
        if (!validId(u)) {
            return;
        }
        DynArray<int>* list = adj.get(u);
        for (int i = 0; i < list->size(); i++) {
            out.pushBack(list->get(i));
        }
    }

    // BFS from u to depth 2 using CircularQueue<int>.
    // Put every user at distance EXACTLY 2 into out, with mutual = number of
    // u's friends who are friends with that user. O(V + E)
    void bfsSuggestions(int u, DynArray<Suggestion>& out) {
        if (!validId(u)) {
            return;
        }
        int n = adj.size();
        int* dist = new int[n];
        int* mutual = new int[n];
        for (int i = 0; i < n; i++) {
            dist[i] = -1;
            mutual[i] = 0;
        }

        CircularQueue<int> q(n);
        dist[u] = 0;
        q.enqueue(u);

        int cur;
        while (q.dequeue(cur)) {
            if (dist[cur] == 2) {
                continue;
            }
            DynArray<int>* list = adj.get(cur);
            for (int i = 0; i < list->size(); i++) {
                int v = list->get(i);
                if (dist[v] == -1) {
                    dist[v] = dist[cur] + 1;
                    q.enqueue(v);
                }
            }
        }

        DynArray<int>* mine = adj.get(u);
        for (int i = 0; i < mine->size(); i++) {
            DynArray<int>* theirs = adj.get(mine->get(i));
            for (int j = 0; j < theirs->size(); j++) {
                int w = theirs->get(j);
                if (dist[w] == 2) {
                    mutual[w]++;
                }
            }
        }

        for (int i = 0; i < n; i++) {
            if (dist[i] == 2) {
                Suggestion s;
                s.userId = i;
                s.mutual = mutual[i];
                out.pushBack(s);
            }
        }

        delete[] dist;
        delete[] mutual;
    }

    // Iterative DFS from u using Stack<int>.
    // Put every user reachable from u (NOT u itself) into out. O(V + E)
    void dfsCircle(int u, DynArray<int>& out) {
        if (!validId(u)) {
            return;
        }
        int n = adj.size();
        bool* visited = new bool[n];
        for (int i = 0; i < n; i++) {
            visited[i] = false;
        }

        Stack<int> st;
        visited[u] = true;
        st.push(u);

        while (!st.isEmpty()) {
            int cur = st.pop();
            if (cur != u) {
                out.pushBack(cur);
            }
            DynArray<int>* list = adj.get(cur);
            for (int i = 0; i < list->size(); i++) {
                int v = list->get(i);
                if (!visited[v]) {
                    visited[v] = true;
                    st.push(v);
                }
            }
        }

        delete[] visited;
    }

    int userCount() {
        return adj.size();
    }
};

// 13. HUFFMAN CODING  (finished games stored compressed in replays.huf)
struct HuffNode {
    unsigned int freq;
    int symbol;        // byte value 0..255, or -1 for an inner node
    int order;         // tie breaker so encode and decode build the SAME tree
    HuffNode* left;
    HuffNode* right;
};

struct HuffmanBlock {
    int symCount;                   // number of different byte values (1..256)
    unsigned char symbols[256];     // the byte values, ascending
    unsigned int  freqs[256];       // how many times each one appears
    unsigned int  bitLen;           // number of valid bits in data
    DynArray<unsigned char> data;   // bit-packed codes (first bit = highest bit of byte 0)
    HuffmanBlock() : symCount(0), bitLen(0) {}
};

// For MinHeap<HuffNode*>: smaller freq first; if equal, smaller order first.
inline bool huffNodeLess(HuffNode* const& a, HuffNode* const& b) {
    // TODO
    return false;
}

class Huffman {
public:
    // Build the tree from block.symbols / block.freqs with MinHeap<HuffNode*>.
    // Give leaves order 0..symCount-1 and each new inner node the next order number.
    // Returns the root (nullptr if symCount == 0).
    static HuffNode* buildTree(HuffmanBlock& block) {
        // TODO
        return nullptr;
    }

    static void freeTree(HuffNode* node) {
        // TODO: post-order delete
    }

    // 1. count the frequency of every byte in raw
    // 2. fill out.symCount, out.symbols (ascending), out.freqs
    // 3. buildTree, make the code of every symbol (left = 0, right = 1)
    //    special case: only ONE distinct symbol -> its code is "0"
    // 4. write the bits of every byte into out.data, set out.bitLen
    // O(n + s log s)
    static void encode(DynArray<unsigned char>& raw, HuffmanBlock& out) {
        // TODO
    }

    // Rebuild the same tree from block, walk the bits, push rawLen bytes into out.
    // Return false if the data is broken (bits run out early, etc).
    static bool decode(HuffmanBlock& block, unsigned int rawLen, DynArray<unsigned char>& out) {
        // TODO
        return false;
    }
};

// 14. BLOOM FILTER  (banned / reserved names at sign-up)
// 2^16 bits = 8 KiB, k = 4 hash functions. No false negatives.
class BloomFilter {
private:
    unsigned char bits[8192];   // 65536 bits

    // i-th bit position (i = 0..3), result 0..65535.
    // Tip (double hashing): (h1 + i * h2) % 65536 with two different string hashes.
    unsigned int bitIndex(const std::string& s, int i) {
        // TODO
        return 0;
    }

public:
    BloomFilter() { clear(); }

    // All bits 0.
    void clear() {
        // TODO
    }

    // Set the 4 bits of s. O(k)
    void add(const std::string& s) {
        // TODO
    }

    // false = surely not added. true = maybe added. O(k)
    bool mightContain(const std::string& s) {
        // TODO
        return false;
    }
};

// 15. SKIP LIST  (replay timeline keyed by (endTime, gameId))
//      max 16 levels, p = 0.5
const int SKIP_MAX_LEVEL = 16;

struct SkipNode {
    unsigned long long endTime;
    int gameId;
    SkipNode* next[SKIP_MAX_LEVEL];   // next[i] = next node on level i
};

class SkipList {
private:
    SkipNode* head;   // sentinel node, no real data
    int level;        // levels in use (1..16)
    int count;

    static bool comesBefore(unsigned long long t1, int g1, unsigned long long t2, int g2) {
        return t1 < t2 || (t1 == t2 && g1 < g2);
    }

    // Start at 1, keep adding 1 while rand() % 2 == 0 and level < 16.
    int randomLevel() {
        int lvl = 1;
        while (rand() % 2 == 0 && lvl < SKIP_MAX_LEVEL) {
            lvl++;
        }
        return lvl;
    }

public:
    SkipList() : head(nullptr), level(1), count(0) {
        head = new SkipNode;
        head->endTime = 0;
        head->gameId = 0;
        for (int i = 0; i < SKIP_MAX_LEVEL; i++) {
            head->next[i] = nullptr;
        }
    }

    ~SkipList() {
        SkipNode* cur = head->next[0];
        while (cur != nullptr) {
            SkipNode* nxt = cur->next[0];
            delete cur;
            cur = nxt;
        }
        delete head;
    }

    SkipList(const SkipList&) = delete;
    SkipList& operator=(const SkipList&) = delete;

    // Order: smaller endTime first; same endTime -> smaller gameId first.
    // Expected O(log n)
    void insert(unsigned long long endTime, int gameId) {
        SkipNode* update[SKIP_MAX_LEVEL];
        SkipNode* cur = head;
        for (int i = level - 1; i >= 0; i--) {
            while (cur->next[i] != nullptr &&
                   comesBefore(cur->next[i]->endTime, cur->next[i]->gameId, endTime, gameId)) {
                cur = cur->next[i];
            }
            update[i] = cur;
        }

        int lvl = randomLevel();
        if (lvl > level) {
            for (int i = level; i < lvl; i++) {
                update[i] = head;
            }
            level = lvl;
        }

        SkipNode* node = new SkipNode;
        node->endTime = endTime;
        node->gameId = gameId;
        for (int i = 0; i < SKIP_MAX_LEVEL; i++) {
            node->next[i] = nullptr;
        }
        for (int i = 0; i < lvl; i++) {
            node->next[i] = update[i]->next[i];
            update[i]->next[i] = node;
        }
        count++;
    }

    // gameIds with from <= endTime <= to, OLDEST first.
    // Search for 'from' from the top level, then walk level 0. O(log n + k)
    void rangeQuery(unsigned long long from, unsigned long long to, DynArray<int>& out) {
        SkipNode* cur = head;
        for (int i = level - 1; i >= 0; i--) {
            while (cur->next[i] != nullptr && cur->next[i]->endTime < from) {
                cur = cur->next[i];
            }
        }
        cur = cur->next[0];
        while (cur != nullptr && cur->endTime <= to) {
            out.pushBack(cur->gameId);
            cur = cur->next[0];
        }
    }

    // The n most recent games, NEWEST first.
    // (Simple way: walk level 0, keep the last n ids, then reverse them.)
    void latest(int n, DynArray<int>& out) {
        if (n <= 0) {
            return;
        }
        int skip = count - n;
        if (skip < 0) {
            skip = 0;
        }
        SkipNode* cur = head->next[0];
        for (int i = 0; i < skip; i++) {
            cur = cur->next[0];
        }
        DynArray<int> tmp;
        while (cur != nullptr) {
            tmp.pushBack(cur->gameId);
            cur = cur->next[0];
        }
        for (int i = tmp.size() - 1; i >= 0; i--) {
            out.pushBack(tmp.get(i));
        }
    }

    int size() {
        return count;
    }
};