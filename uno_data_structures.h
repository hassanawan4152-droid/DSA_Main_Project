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
        int newCap = (capacity == 0) ? 4 : capacity * 2;
        T* newData = new T[newCap];
        for (int i = 0; i < count; i++) {
            newData[i] = data[i];
        }
        delete[] data;
        data = newData;
        capacity = newCap;
    }

public:
    DynArray() : data(nullptr), count(0), capacity(0) {}

    ~DynArray() {
        delete[] data;
        data = nullptr;
    }

    DynArray(const DynArray&) = delete;
    DynArray& operator=(const DynArray&) = delete;

    // Add at the end. Amortised O(1).
    void pushBack(const T& value) {
        T copy = value;   // value may point inside our own array, copy before grow()
        if (count == capacity) {
            grow();
        }
        data[count++] = copy;
    }

    // Item at index (0 .. size()-1). O(1).
    T& get(int index) {
        return data[index];
    }

    // Overwrite the item at index. O(1).
    void set(int index, const T& value) {
        data[index] = value;
    }

    // Remove the item at index and shift the rest one step left. O(n).
    void removeAt(int index) {
        if (index < 0 || index >= count) {
            return;
        }
        for (int i = index; i < count - 1; i++) {
            data[i] = data[i + 1];
        }
        count--;
    }

    // Remove and return the LAST item. O(1). Only called when not empty.
    T popBack() {
        count--;
        return data[count];
    }

    int size() {
        return count;
    }

    bool isEmpty() {
        return count == 0;
    }

    // Remove all items (you may keep the memory).
    void clear() {
        count = 0;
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
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 13; c++) {
                cells[r][c] = 0;
            }
        }
    }

    // Add 1 to cells[row][col]. O(1).
    void add(int row, int col) {
        if (row < 0 || row >= 5 || col < 0 || col >= 13) {
            return;
        }
        cells[row][col]++;
    }

    int get(int row, int col) {
        if (row < 0 || row >= 5 || col < 0 || col >= 13) {
            return 0;
        }
        return cells[row][col];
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

    BSTNode* insertRec(BSTNode* node, const std::string& key, int userId) {
        if (node == nullptr) {
            BSTNode* n = new BSTNode;
            n->key = key;
            n->userId = userId;
            n->left = nullptr;
            n->right = nullptr;
            count++;
            return n;
        }
        if (key < node->key) {
            node->left = insertRec(node->left, key, userId);
        } else if (key > node->key) {
            node->right = insertRec(node->right, key, userId);
        } else {
            node->userId = userId;   // same key: just update
        }
        return node;
    }

    BSTNode* findMin(BSTNode* node) {
        while (node->left != nullptr) {
            node = node->left;
        }
        return node;
    }

    BSTNode* removeRec(BSTNode* node, const std::string& key, bool& found) {
        if (node == nullptr) {
            return nullptr;
        }
        if (key < node->key) {
            node->left = removeRec(node->left, key, found);
        } else if (key > node->key) {
            node->right = removeRec(node->right, key, found);
        } else {
            found = true;
            if (node->left == nullptr) {            // leaf or only right child
                BSTNode* r = node->right;
                delete node;
                return r;
            }
            if (node->right == nullptr) {           // only left child
                BSTNode* l = node->left;
                delete node;
                return l;
            }
            // two children: copy the smallest key of the right side, then delete that node
            BSTNode* m = findMin(node->right);
            node->key = m->key;
            node->userId = m->userId;
            bool dummy = false;
            node->right = removeRec(node->right, m->key, dummy);
        }
        return node;
    }

    void inOrderRec(BSTNode* node, DynArray<int>& out, int limit) {
        if (node == nullptr || out.size() >= limit) {
            return;
        }
        inOrderRec(node->left, out, limit);
        if (out.size() < limit) {
            out.pushBack(node->userId);
        }
        inOrderRec(node->right, out, limit);
    }

    void prefixRec(BSTNode* node, const std::string& prefix, DynArray<int>& out, int limit) {
        if (node == nullptr || out.size() >= limit) {
            return;
        }
        bool starts = node->key.compare(0, prefix.size(), prefix) == 0;
        // left side only has smaller keys: useless when node->key < prefix
        if (!(node->key < prefix)) {
            prefixRec(node->left, prefix, out, limit);
        }
        if (starts && out.size() < limit) {
            out.pushBack(node->userId);
        }
        // right side only has bigger keys: useful only if node->key < prefix or it matches
        if (node->key < prefix || starts) {
            prefixRec(node->right, prefix, out, limit);
        }
    }

    void destroy(BSTNode* node) {
        if (node == nullptr) {
            return;
        }
        destroy(node->left);
        destroy(node->right);
        delete node;
    }

public:
    PlayerBST() : root(nullptr), count(0) {}

    ~PlayerBST() {
        destroy(root);
        root = nullptr;
    }

    PlayerBST(const PlayerBST&) = delete;
    PlayerBST& operator=(const PlayerBST&) = delete;

    // Add (key, userId). If the key already exists, just update userId.
    // avg O(log n), worst O(n).
    void insert(const std::string& key, int userId) {
        root = insertRec(root, key, userId);
    }

    // true and outId = userId when found.
    bool search(const std::string& key, int& outId) {
        BSTNode* n = root;
        while (n != nullptr) {
            if (key < n->key) {
                n = n->left;
            } else if (key > n->key) {
                n = n->right;
            } else {
                outId = n->userId;
                return true;
            }
        }
        return false;
    }

    // Delete the node with this key (leaf / one child / two children). false if not found.
    bool remove(const std::string& key) {
        bool found = false;
        root = removeRec(root, key, found);
        if (found) {
            count--;
        }
        return found;
    }

    // IN-ORDER traversal (alphabetical order). Put at most 'limit' userIds into out.
    void inOrder(DynArray<int>& out, int limit) {
        inOrderRec(root, out, limit);
    }

    // Like inOrder, but only keys that START WITH prefix. At most 'limit' userIds.
    // Tip: you can skip a left subtree when node->key < prefix.
    void prefixSearch(const std::string& prefix, DynArray<int>& out, int limit) {
        prefixRec(root, prefix, out, limit);
    }

    int size() {
        return count;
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
    // Layout: WORSE players go to the LEFT, BETTER players go to the RIGHT.
    // So reverse in-order (right, node, left) visits the best player first.

    // -1 if (s1,u1) is worse than (s2,u2), +1 if better, 0 if same.
    static int compareKeys(int s1, int u1, int s2, int u2) {
        if (s1 != s2) {
            return s1 < s2 ? -1 : 1;
        }
        if (u1 != u2) {
            return u1 > u2 ? -1 : 1;     // bigger userId = worse
        }
        return 0;
    }

    static int height(AVLNode* n) { return n ? n->height : 0; }
    static int sizeOf(AVLNode* n) { return n ? n->subtreeSize : 0; }

    static void update(AVLNode* n) {
        int hl = height(n->left);
        int hr = height(n->right);
        n->height = 1 + (hl > hr ? hl : hr);
        n->subtreeSize = 1 + sizeOf(n->left) + sizeOf(n->right);
    }

    static AVLNode* rotateRight(AVLNode* y) {
        AVLNode* x = y->left;
        y->left = x->right;
        x->right = y;
        update(y);
        update(x);
        return x;
    }

    static AVLNode* rotateLeft(AVLNode* x) {
        AVLNode* y = x->right;
        x->right = y->left;
        y->left = x;
        update(x);
        update(y);
        return y;
    }

    static int balance(AVLNode* n) {
        return height(n->left) - height(n->right);
    }

    // update the node, then fix it with LL, RR, LR or RL rotation if needed
    static AVLNode* rebalance(AVLNode* n) {
        update(n);
        int b = balance(n);
        if (b > 1) {                                   // left heavy
            if (balance(n->left) < 0) {                // LR
                n->left = rotateLeft(n->left);
            }
            return rotateRight(n);                     // LL
        }
        if (b < -1) {                                  // right heavy
            if (balance(n->right) > 0) {               // RL
                n->right = rotateRight(n->right);
            }
            return rotateLeft(n);                      // RR
        }
        return n;
    }

    AVLNode* insertRec(AVLNode* node, int score, int userId) {
        if (node == nullptr) {
            AVLNode* n = new AVLNode;
            n->score = score;
            n->userId = userId;
            n->height = 1;
            n->subtreeSize = 1;
            n->left = nullptr;
            n->right = nullptr;
            return n;
        }
        int c = compareKeys(score, userId, node->score, node->userId);
        if (c < 0) {
            node->left = insertRec(node->left, score, userId);
        } else if (c > 0) {
            node->right = insertRec(node->right, score, userId);
        } else {
            return node;      // exact same entry already there
        }
        return rebalance(node);
    }

    AVLNode* removeRec(AVLNode* node, int score, int userId) {
        if (node == nullptr) {
            return nullptr;
        }
        int c = compareKeys(score, userId, node->score, node->userId);
        if (c < 0) {
            node->left = removeRec(node->left, score, userId);
        } else if (c > 0) {
            node->right = removeRec(node->right, score, userId);
        } else {
            if (node->left == nullptr || node->right == nullptr) {
                AVLNode* child = node->left ? node->left : node->right;
                delete node;
                return child;
            }
            // two children: take the smallest (worst) node of the right side
            AVLNode* m = node->right;
            while (m->left != nullptr) {
                m = m->left;
            }
            node->score = m->score;
            node->userId = m->userId;
            node->right = removeRec(node->right, m->score, m->userId);
        }
        return rebalance(node);
    }

    void topRec(AVLNode* node, int n, DynArray<int>& out) {
        if (node == nullptr || out.size() >= n) {
            return;
        }
        topRec(node->right, n, out);
        if (out.size() < n) {
            out.pushBack(node->userId);
        }
        topRec(node->left, n, out);
    }

    void destroy(AVLNode* node) {
        if (node == nullptr) {
            return;
        }
        destroy(node->left);
        destroy(node->right);
        delete node;
    }

public:
    LeaderboardAVL() : root(nullptr) {}

    ~LeaderboardAVL() {
        destroy(root);
        root = nullptr;
    }

    LeaderboardAVL(const LeaderboardAVL&) = delete;
    LeaderboardAVL& operator=(const LeaderboardAVL&) = delete;

    // O(log n). The server calls this when a user signs up (score 0)
    // and again (after remove) every time the score changes.
    void insert(int score, int userId) {
        root = insertRec(root, score, userId);
    }

    // O(log n). Remove the exact (score, userId) node.
    void remove(int score, int userId) {
        root = removeRec(root, score, userId);
    }

    // Rank of (score, userId): 1 = best player. 0 if not in the tree.
    // O(log n) using subtreeSize.
    int rankOf(int score, int userId) {
        int better = 0;     // how many players are better than the target
        AVLNode* n = root;
        while (n != nullptr) {
            int c = compareKeys(score, userId, n->score, n->userId);
            if (c == 0) {
                return better + sizeOf(n->right) + 1;
            }
            if (c < 0) {
                // target is worse than n: n and its whole right side are better
                better += sizeOf(n->right) + 1;
                n = n->left;
            } else {
                n = n->right;
            }
        }
        return 0;
    }

    // Best n players, best first (reverse in-order, stop after n). O(log n + n)
    void topN(int n, DynArray<int>& outUserIds) {
        if (n <= 0) {
            return;
        }
        topRec(root, outUserIds.size() + n, outUserIds);
    }

    int size() {
        return sizeOf(root);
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
        unsigned int h = 2166136261u;
        for (size_t i = 0; i < key.size(); i++) {
            h ^= (unsigned char)key[i];
            h *= 16777619u;
        }
        return h;
    }

    // Make a new bucket array of double size and move every entry into it.
    void rehash() {
        int newCount = bucketCount * 2;
        HashEntry<V>** nb = new HashEntry<V>*[newCount];
        for (int i = 0; i < newCount; i++) {
            nb[i] = nullptr;
        }
        for (int i = 0; i < bucketCount; i++) {
            HashEntry<V>* e = buckets[i];
            while (e != nullptr) {
                HashEntry<V>* nxt = e->next;
                unsigned int idx = fnv1a(e->key) % (unsigned int)newCount;
                e->next = nb[idx];
                nb[idx] = e;
                e = nxt;
            }
        }
        delete[] buckets;
        buckets = nb;
        bucketCount = newCount;
    }

public:
    HashTable() : buckets(nullptr), bucketCount(64), count(0) {
        buckets = new HashEntry<V>*[bucketCount];
        for (int i = 0; i < bucketCount; i++) {
            buckets[i] = nullptr;
        }
    }

    ~HashTable() {
        for (int i = 0; i < bucketCount; i++) {
            HashEntry<V>* e = buckets[i];
            while (e != nullptr) {
                HashEntry<V>* nxt = e->next;
                delete e;
                e = nxt;
            }
        }
        delete[] buckets;
        buckets = nullptr;
    }

    HashTable(const HashTable&) = delete;
    HashTable& operator=(const HashTable&) = delete;

    // Insert, or update the value if the key exists. avg O(1)
    void put(const std::string& key, const V& value) {
        unsigned int idx = fnv1a(key) % (unsigned int)bucketCount;
        HashEntry<V>* e = buckets[idx];
        while (e != nullptr) {
            if (e->key == key) {
                e->value = value;
                return;
            }
            e = e->next;
        }
        HashEntry<V>* n = new HashEntry<V>;
        n->key = key;
        n->value = value;
        n->next = buckets[idx];
        buckets[idx] = n;
        count++;
        if (count * 4 > bucketCount * 3) {      // count > 0.75 * bucketCount
            rehash();
        }
    }

    // true and out = value if the key exists.
    bool get(const std::string& key, V& out) {
        unsigned int idx = fnv1a(key) % (unsigned int)bucketCount;
        HashEntry<V>* e = buckets[idx];
        while (e != nullptr) {
            if (e->key == key) {
                out = e->value;
                return true;
            }
            e = e->next;
        }
        return false;
    }

    // Delete the key. false if not found.
    bool remove(const std::string& key) {
        unsigned int idx = fnv1a(key) % (unsigned int)bucketCount;
        HashEntry<V>* e = buckets[idx];
        HashEntry<V>* prev = nullptr;
        while (e != nullptr) {
            if (e->key == key) {
                if (prev == nullptr) {
                    buckets[idx] = e->next;
                } else {
                    prev->next = e->next;
                }
                delete e;
                count--;
                return true;
            }
            prev = e;
            e = e->next;
        }
        return false;
    }

    bool contains(const std::string& key) {
        unsigned int idx = fnv1a(key) % (unsigned int)bucketCount;
        HashEntry<V>* e = buckets[idx];
        while (e != nullptr) {
            if (e->key == key) {
                return true;
            }
            e = e->next;
        }
        return false;
    }

    int size() {
        return count;
    }

    // Push every key into out (used to delete expired sessions).
    void collectKeys(DynArray<std::string>& out) {
        for (int i = 0; i < bucketCount; i++) {
            HashEntry<V>* e = buckets[i];
            while (e != nullptr) {
                out.pushBack(e->key);
                e = e->next;
            }
        }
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
    if (a->freq != b->freq) {
        return a->freq < b->freq;
    }
    return a->order < b->order;
}

class Huffman {
private:
    // Walk the tree and write the code (string of '0' / '1') of every leaf.
    static void makeCodes(HuffNode* node, std::string& current, std::string* codes) {
        if (node == nullptr) {
            return;
        }
        if (node->left == nullptr && node->right == nullptr) {
            codes[node->symbol] = current.empty() ? std::string("0") : current;   // single symbol -> "0"
            return;
        }
        current.push_back('0');
        makeCodes(node->left, current, codes);
        current.pop_back();
        current.push_back('1');
        makeCodes(node->right, current, codes);
        current.pop_back();
    }

public:
    // Build the tree from block.symbols / block.freqs with MinHeap<HuffNode*>.
    // Give leaves order 0..symCount-1 and each new inner node the next order number.
    // Returns the root (nullptr if symCount == 0).
    static HuffNode* buildTree(HuffmanBlock& block) {
        if (block.symCount <= 0) {
            return nullptr;
        }
        MinHeap<HuffNode*> heap(huffNodeLess);
        for (int i = 0; i < block.symCount; i++) {
            HuffNode* leaf = new HuffNode;
            leaf->freq = block.freqs[i];
            leaf->symbol = block.symbols[i];
            leaf->order = i;
            leaf->left = nullptr;
            leaf->right = nullptr;
            heap.insert(leaf);
        }
        int nextOrder = block.symCount;
        while (heap.size() > 1) {
            HuffNode* a = nullptr;
            HuffNode* b = nullptr;
            heap.extractMin(a);
            heap.extractMin(b);
            HuffNode* parent = new HuffNode;
            parent->freq = a->freq + b->freq;
            parent->symbol = -1;
            parent->order = nextOrder++;
            parent->left = a;
            parent->right = b;
            heap.insert(parent);
        }
        HuffNode* root = nullptr;
        heap.extractMin(root);
        return root;
    }

    static void freeTree(HuffNode* node) {
        if (node == nullptr) {
            return;
        }
        freeTree(node->left);
        freeTree(node->right);
        delete node;
    }

    // 1. count the frequency of every byte in raw
    // 2. fill out.symCount, out.symbols (ascending), out.freqs
    // 3. buildTree, make the code of every symbol (left = 0, right = 1)
    //    special case: only ONE distinct symbol -> its code is "0"
    // 4. write the bits of every byte into out.data, set out.bitLen
    // O(n + s log s)
    static void encode(DynArray<unsigned char>& raw, HuffmanBlock& out) {
        unsigned int freq[256];
        for (int i = 0; i < 256; i++) {
            freq[i] = 0;
        }
        for (int i = 0; i < raw.size(); i++) {
            freq[raw.get(i)]++;
        }

        out.symCount = 0;
        out.bitLen = 0;
        out.data.clear();
        for (int s = 0; s < 256; s++) {
            if (freq[s] > 0) {
                out.symbols[out.symCount] = (unsigned char)s;
                out.freqs[out.symCount] = freq[s];
                out.symCount++;
            }
        }
        if (out.symCount == 0) {
            return;
        }

        HuffNode* root = buildTree(out);
        std::string codes[256];
        std::string current;
        makeCodes(root, current, codes);
        freeTree(root);

        unsigned int bitPos = 0;
        for (int i = 0; i < raw.size(); i++) {
            const std::string& code = codes[raw.get(i)];
            for (size_t k = 0; k < code.size(); k++) {
                if (bitPos % 8 == 0) {
                    out.data.pushBack(0);
                }
                if (code[k] == '1') {
                    out.data.get((int)(bitPos / 8)) |= (unsigned char)(1u << (7 - (bitPos % 8)));
                }
                bitPos++;
            }
        }
        out.bitLen = bitPos;
    }

    // Rebuild the same tree from block, walk the bits, push rawLen bytes into out.
    // Return false if the data is broken (bits run out early, etc).
    static bool decode(HuffmanBlock& block, unsigned int rawLen, DynArray<unsigned char>& out) {
        out.clear();
        if (rawLen == 0) {
            return true;
        }
        if (block.symCount <= 0 || block.symCount > 256) {
            return false;
        }
        if ((block.bitLen + 7) / 8 > (unsigned int)block.data.size()) {
            return false;
        }

        HuffNode* root = buildTree(block);
        if (root == nullptr) {
            return false;
        }

        bool ok = true;
        if (root->left == nullptr && root->right == nullptr) {
            // only one symbol: each byte took one bit ("0")
            if (block.bitLen < rawLen) {
                ok = false;
            } else {
                for (unsigned int i = 0; i < rawLen; i++) {
                    out.pushBack((unsigned char)root->symbol);
                }
            }
        } else {
            HuffNode* node = root;
            for (unsigned int bit = 0; bit < block.bitLen && (unsigned int)out.size() < rawLen; bit++) {
                int b = (block.data.get((int)(bit / 8)) >> (7 - (bit % 8))) & 1;
                node = b ? node->right : node->left;
                if (node == nullptr) {
                    ok = false;
                    break;
                }
                if (node->left == nullptr && node->right == nullptr) {
                    out.pushBack((unsigned char)node->symbol);
                    node = root;
                }
            }
        }

        freeTree(root);
        return ok && (unsigned int)out.size() == rawLen;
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
        unsigned int h1 = 2166136261u;                 // FNV-1a
        for (size_t k = 0; k < s.size(); k++) {
            h1 ^= (unsigned char)s[k];
            h1 *= 16777619u;
        }
        unsigned int h2 = 5381u;                       // djb2
        for (size_t k = 0; k < s.size(); k++) {
            h2 = h2 * 33u + (unsigned char)s[k];
        }
        h2 |= 1u;                                      // keep it odd so the 4 positions differ
        return (h1 + (unsigned int)i * h2) % 65536u;
    }

public:
    BloomFilter() { clear(); }

    // All bits 0.
    void clear() {
        for (int i = 0; i < 8192; i++) {
            bits[i] = 0;
        }
    }

    // Set the 4 bits of s. O(k)
    void add(const std::string& s) {
        for (int i = 0; i < 4; i++) {
            unsigned int idx = bitIndex(s, i);
            bits[idx / 8] |= (unsigned char)(1u << (idx % 8));
        }
    }

    // false = surely not added. true = maybe added. O(k)
    bool mightContain(const std::string& s) {
        for (int i = 0; i < 4; i++) {
            unsigned int idx = bitIndex(s, i);
            if ((bits[idx / 8] & (1u << (idx % 8))) == 0) {
                return false;
            }
        }
        return true;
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