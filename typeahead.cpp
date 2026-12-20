/*
 * TypeAhead  -  word completion and autocorrect
 * CS-214 Data Structures & Algorithms semester project
 *
 * Muhammad Abdullah Ijaz (2025436)
 * Muhammad Bilal Akram   (2025497)
 *
 * What it does: you type a word and it either finishes it for you
 * ("prog" -> "program") or fixes it ("recieve" -> "receive").
 * File used:  dictionary.txt  ->  one line per word, written as  word|frequency
 */

#include <iostream>
#include <fstream>
#include <string>
#include <cstdlib>   // atoi
#include <ctime>     // clock (only for the timing test)
using namespace std;

// Constants (we use fixed-size arrays, so we need limits)

const int MAX_WORDS   = 5000;   // biggest dictionary we support
const int MAX_LEN     = 30;     // longest word we accept
const int HASH_SIZE   = 1009;   // number of hash buckets (a prime number)
const int MAX_RESULTS = 50;     // max completions we collect from the trie
const int MAX_CAND    = 1000;   // max autocorrect candidates we look at
const int MAX_FIXES   = 9;      // how many autocorrect suggestions we keep
const int MAX_UNDO    = 100;    // size of the undo stack
const string ADMIN_PASSWORD = "admin123";

//  PART 1: DATA STRUCTURES
// ===============================================================

// ---------------------------------------------------------------
// 1. Dictionary (plain arrays)
//    A word's position in these arrays is its ID. Everything else
//    (hash map, trie, lists) only stores that ID.
// ---------------------------------------------------------------
class Dictionary {
public:
    string words[MAX_WORDS];
    int freq[MAX_WORDS];     // how often each word is used
    int count;

    Dictionary() { count = 0; }

    // adds a word at the end and returns its ID (-1 if the array is full)
    int add(string w, int f) {
        if (count >= MAX_WORDS) return -1;
        words[count] = w;
        freq[count] = f;
        count++;
        return count - 1;
    }
};

// ---------------------------------------------------------------
// 2. Hash map: word -> ID
//    Each bucket is a singly linked list (chaining), so two words
//    that land in the same bucket can still live together.
//    Average lookup O(L) (we read the L letters), worst case O(n).
// ---------------------------------------------------------------
class HashNode {
public:
    string word;
    int id;
    HashNode* next;
    HashNode(string w, int i) { word = w; id = i; next = NULL; }
};

class HashMap {
private:
    HashNode* table[HASH_SIZE];

    // turns a word into a bucket number
    int hashOf(string w) {
        int h = 0;
        for (int i = 0; i < (int)w.length(); i++)
            h = (h * 31 + w[i]) % HASH_SIZE;
        return h;
    }

public:
    HashMap() {
        for (int i = 0; i < HASH_SIZE; i++) table[i] = NULL;
    }

    void insert(string w, int id) {
        int h = hashOf(w);
        HashNode* n = new HashNode(w, id);
        n->next = table[h];          // put the new node at the front of the chain
        table[h] = n;
    }

    // returns the ID of the word, or -1 if the word is not in the dictionary
    int find(string w) {
        HashNode* cur = table[hashOf(w)];
        while (cur != NULL) {
            if (cur->word == w) return cur->id;
            cur = cur->next;
        }
        return -1;
    }
};

// ---------------------------------------------------------------
// 3. Trie (a tree where each level is one letter)
//    Used for word completion. Following a prefix down the trie
//    takes O(L), then we collect every word below that point.
// ---------------------------------------------------------------
class TrieNode {
public:
    TrieNode* child[26];   // one pointer for each letter a..z
    int wordId;            // ID of the word that ends here, -1 if none
    TrieNode() {
        for (int i = 0; i < 26; i++) child[i] = NULL;
        wordId = -1;
    }
};

class Trie {
private:
    TrieNode* root;

    // RECURSION: visit this node and every node below it.
    // Whenever a word ends at a node, we save its ID.
    void collect(TrieNode* node, int out[], int& n) {
        if (node == NULL || n >= MAX_RESULTS) return;
        if (node->wordId != -1) out[n++] = node->wordId;
        for (int i = 0; i < 26; i++)
            collect(node->child[i], out, n);
    }

public:
    Trie() { root = new TrieNode(); }

    void insert(string w, int id) {
        TrieNode* cur = root;
        for (int i = 0; i < (int)w.length(); i++) {
            int c = w[i] - 'a';
            if (cur->child[c] == NULL) cur->child[c] = new TrieNode();
            cur = cur->child[c];
        }
        cur->wordId = id;
    }

    // fills out[] with the IDs of all words starting with prefix
    int completions(string prefix, int out[]) {
        TrieNode* cur = root;
        for (int i = 0; i < (int)prefix.length(); i++) {
            cur = cur->child[prefix[i] - 'a'];
            if (cur == NULL) return 0;      // nobody starts with this prefix
        }
        int n = 0;
        collect(cur, out, n);
        return n;
    }
};

// ---------------------------------------------------------------
// 4. Doubly linked list: the sentence the user is typing
//    prev + next pointers let us print it forwards AND backwards,
//    and removing the last word is O(1) because we keep a tail.
// ---------------------------------------------------------------
class SentenceNode {
public:
    string word;
    SentenceNode* prev;
    SentenceNode* next;
    SentenceNode(string w) { word = w; prev = NULL; next = NULL; }
};

class Sentence {
public:
    SentenceNode* head;
    SentenceNode* tail;

    Sentence() { head = NULL; tail = NULL; }

    void append(string w) {
        SentenceNode* n = new SentenceNode(w);
        if (tail == NULL) {            // first word
            head = n;
            tail = n;
        } else {
            tail->next = n;
            n->prev = tail;
            tail = n;
        }
    }

    void removeLast() {
        if (tail == NULL) return;
        SentenceNode* old = tail;
        tail = tail->prev;
        if (tail == NULL) head = NULL;   // list became empty
        else tail->next = NULL;
        delete old;
    }

    void printForward() {
        for (SentenceNode* p = head; p != NULL; p = p->next) cout << p->word << " ";
        cout << endl;
    }

    void printBackward() {
        for (SentenceNode* p = tail; p != NULL; p = p->prev) cout << p->word << " ";
        cout << endl;
    }
};

// ---------------------------------------------------------------
// 5. Stack using an ARRAY: the undo stack
//    (last word typed is the first one undone)
// ---------------------------------------------------------------
class ArrayStack {
private:
    string items[MAX_UNDO];
    int top;
public:
    ArrayStack() { top = -1; }

    void push(string w) {
        if (top == MAX_UNDO - 1) {          // full: throw away the oldest word
            for (int i = 0; i < top; i++) items[i] = items[i + 1];
            top--;
        }
        items[++top] = w;
    }

    string pop() {
        if (top == -1) return "";           // empty
        return items[top--];
    }
};

// ---------------------------------------------------------------
// 6. Stack using a LINKED LIST: the redo stack
// ---------------------------------------------------------------
class StackNode {
public:
    string word;
    StackNode* next;
    StackNode(string w) { word = w; next = NULL; }
};

class LinkedStack {
private:
    StackNode* top;
public:
    LinkedStack() { top = NULL; }

    void push(string w) {
        StackNode* n = new StackNode(w);
        n->next = top;
        top = n;
    }

    string pop() {
        if (top == NULL) return "";
        StackNode* old = top;
        string w = old->word;
        top = top->next;
        delete old;
        return w;
    }

    void clear() {
        while (top != NULL) pop();
    }
};

// ---------------------------------------------------------------
// 7. Queue using a CIRCULAR ARRAY: remembers the last 5 words typed
//    When it is full, the oldest word is dequeued to make room.
// ---------------------------------------------------------------
class ArrayQueue {
private:
    string items[5];
    int front;
    int size;
public:
    ArrayQueue() { front = 0; size = 0; }

    void dequeue() {
        if (size == 0) return;
        front = (front + 1) % 5;      // wrap around the end of the array
        size--;
    }

    void enqueue(string w) {
        if (size == 5) dequeue();
        items[(front + size) % 5] = w;
        size++;
    }

    void print() {
        if (size == 0) { cout << "(nothing typed yet)" << endl; return; }
        for (int i = 0; i < size; i++) cout << items[(front + i) % 5] << " ";
        cout << endl;
    }
};

// ---------------------------------------------------------------
// 8. Queue using a LINKED LIST: new words waiting to be learned
//    First word in is the first word out (FIFO).
// ---------------------------------------------------------------
class QueueNode {
public:
    string word;
    QueueNode* next;
    QueueNode(string w) { word = w; next = NULL; }
};

class LinkedQueue {
private:
    QueueNode* front;
    QueueNode* rear;
public:
    LinkedQueue() { front = NULL; rear = NULL; }

    bool isEmpty() { return front == NULL; }

    void enqueue(string w) {
        QueueNode* n = new QueueNode(w);
        if (rear == NULL) { front = n; rear = n; }
        else { rear->next = n; rear = n; }
    }

    string dequeue() {
        if (front == NULL) return "";
        QueueNode* old = front;
        string w = old->word;
        front = front->next;
        if (front == NULL) rear = NULL;
        delete old;
        return w;
    }
};

// ---------------------------------------------------------------
// 9. Circular linked list: the "press n for more" suggestions
//    It holds the IDs of the completions (or corrections).
//    The last node points back to the first, so after the final
//    suggestion we wrap around to the start.
// ---------------------------------------------------------------
class CircleNode {
public:
    int id;
    CircleNode* next;
    CircleNode(int i) { id = i; next = NULL; }
};

class CircularList {
private:
    CircleNode* tail;   // tail->next is the head
    CircleNode* cur;    // where we are currently showing from
    int size;
public:
    CircularList() { tail = NULL; cur = NULL; size = 0; }

    void add(int id) {
        CircleNode* n = new CircleNode(id);
        if (tail == NULL) {
            n->next = n;            // a single node points to itself
            tail = n;
            cur = n;
        } else {
            n->next = tail->next;   // new node points to the head
            tail->next = n;
            tail = n;
        }
        size++;
    }

    // copies up to 3 IDs starting at the current spot
    int peek(int out[]) {
        int n = 0;
        CircleNode* p = cur;
        while (p != NULL && n < 3 && n < size) {
            out[n++] = p->id;
            p = p->next;
        }
        return n;
    }

    bool hasMore() { return size > 3; }   // is there anything beyond the first 3?

    void advance() {                      // move forward 3 spots (wraps around)
        for (int i = 0; i < 3 && cur != NULL; i++) cur = cur->next;
    }

    void clear() {
        if (tail == NULL) return;
        CircleNode* p = tail->next;
        tail->next = NULL;          // break the circle first so the loop can stop
        while (p != NULL) {
            CircleNode* q = p->next;
            delete p;
            p = q;
        }
        tail = NULL;
        cur = NULL;
        size = 0;
    }
};

// ===============================================================
//  PART 2: GLOBAL DATA (one copy shared by the whole program)
// ===============================================================
Dictionary  dict;
HashMap     hashMap;
Trie        trie;
LinkedQueue learnQueue;          // unknown words typed by the user
int sortedIds[MAX_WORDS];        // word IDs sorted by word length
int sortedCount = 0;

// ===============================================================
//  PART 3: SORTING, SEARCHING AND EDIT DISTANCE
// ===============================================================

// BUBBLE SORT: sorts word IDs by frequency, highest first. O(k^2)
// We use it on the (short) list of completions, and once for the
// admin statistics.
void bubbleSort(int ids[], int n) {
    for (int pass = 0; pass < n - 1; pass++) {
        bool swapped = false;
        for (int j = 0; j < n - 1 - pass; j++) {
            if (dict.freq[ids[j]] < dict.freq[ids[j + 1]]) {
                int t = ids[j]; ids[j] = ids[j + 1]; ids[j + 1] = t;
                swapped = true;
            }
        }
        if (!swapped) break;        // already sorted, stop early
    }
}

// INSERTION SORT: sorts ids[] by keys[] from small to large. O(n^2)
// Good for short lists like the autocorrect candidates.
// Think of sorting playing cards in your hand.
void insertionSort(int ids[], int keys[], int n) {
    for (int i = 1; i < n; i++) {
        int id = ids[i];
        int key = keys[i];
        int j = i - 1;
        while (j >= 0 && keys[j] > key) {   // shift bigger ones to the right
            ids[j + 1] = ids[j];
            keys[j + 1] = keys[j];
            j--;
        }
        ids[j + 1] = id;
        keys[j + 1] = key;
    }
}

// MERGE SORT (recursive): sorts word IDs by word length. O(n log n)
// Idea: split in half, sort each half, then merge the two sorted halves.
void merge(int a[], int tmp[], int lo, int mid, int hi) {
    int i = lo, j = mid + 1, k = lo;
    while (i <= mid && j <= hi) {
        if (dict.words[a[i]].length() <= dict.words[a[j]].length()) tmp[k++] = a[i++];
        else tmp[k++] = a[j++];
    }
    while (i <= mid) tmp[k++] = a[i++];
    while (j <= hi)  tmp[k++] = a[j++];
    for (k = lo; k <= hi; k++) a[k] = tmp[k];
}

void mergeSort(int a[], int tmp[], int lo, int hi) {
    if (lo >= hi) return;           // base case: 0 or 1 element
    int mid = (lo + hi) / 2;
    mergeSort(a, tmp, lo, mid);
    mergeSort(a, tmp, mid + 1, hi);
    merge(a, tmp, lo, mid, hi);
}

// puts all IDs in sortedIds[] and sorts them by length
void rebuildSorted() {
    static int tmp[MAX_WORDS];
    sortedCount = dict.count;
    for (int i = 0; i < sortedCount; i++) sortedIds[i] = i;
    mergeSort(sortedIds, tmp, 0, sortedCount - 1);
}

// BINARY SEARCH: index of the first word whose length is >= len. O(log n)
// This works because sortedIds[] is sorted by length.
int firstWithLength(int len) {
    int lo = 0, hi = sortedCount;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if ((int)dict.words[sortedIds[mid]].length() < len) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

int min3(int a, int b, int c) {
    int m = a;
    if (b < m) m = b;
    if (c < m) m = c;
    return m;
}

// EDIT DISTANCE with a 2D array. O(L^2)
// d[i][j] = fewest changes to turn the first i letters of a into the
// first j letters of b. A change is insert, delete or replace a letter.
// Bonus rule: swapping two neighbouring letters (recieve -> receive) costs 1.
int editDistance(string a, string b) {
    int d[MAX_LEN + 1][MAX_LEN + 1];
    int n = a.length(), m = b.length();

    for (int i = 0; i <= n; i++) d[i][0] = i;   // delete all letters of a
    for (int j = 0; j <= m; j++) d[0][j] = j;   // insert all letters of b

    for (int i = 1; i <= n; i++) {
        for (int j = 1; j <= m; j++) {
            int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            d[i][j] = min3(d[i - 1][j] + 1,          // delete
                           d[i][j - 1] + 1,          // insert
                           d[i - 1][j - 1] + cost);  // replace (or match)
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
                if (d[i - 2][j - 2] + 1 < d[i][j]) d[i][j] = d[i - 2][j - 2] + 1;
            }
        }
    }
    return d[n][m];
}

// ===============================================================
//  PART 4: HELPER FUNCTIONS
// ===============================================================

// lower-cases the text and keeps only the letters a-z
string cleanWord(string s) {
    string out = "";
    for (int i = 0; i < (int)s.length(); i++) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
        if (c >= 'a' && c <= 'z' && (int)out.length() < MAX_LEN) out += c;
    }
    return out;
}

// true if s is 1..30 letters and every letter is a-z (used when loading the file)
bool isPlainWord(string s) {
    if (s.length() == 0 || (int)s.length() > MAX_LEN) return false;
    for (int i = 0; i < (int)s.length(); i++)
        if (s[i] < 'a' || s[i] > 'z') return false;
    return true;
}

// removes the '\r' that Windows puts at the end of a line
string stripCR(string s) {
    if (s.length() > 0 && s[s.length() - 1] == '\r') s.erase(s.length() - 1);
    return s;
}

// adds a word everywhere it needs to be (array, hash map, trie).
// If the word already exists we only increase its frequency.
int addWord(string w, int f) {
    int id = hashMap.find(w);
    if (id != -1) { dict.freq[id] += f; return id; }
    id = dict.add(w, f);
    if (id == -1) return -1;               // dictionary is full
    hashMap.insert(w, id);
    trie.insert(w, id);
    return id;
}

// ---------------------------------------------------------------
// The two features
// ---------------------------------------------------------------

// FEATURE 1: word completion. Trie + recursion + bubble sort.
// Returns how many words start with the prefix, most used first.
int getCompletions(string prefix, int out[]) {
    int n = trie.completions(prefix, out);
    bubbleSort(out, n);
    return n;
}

// FEATURE 2: autocorrect. Binary search + edit distance + insertion sort.
// Returns the best few fixes (closest first, then most used first).
int getCorrections(string w, int out[]) {
    int cand[MAX_CAND];
    int keys[MAX_CAND];
    int n = 0;
    int len = w.length();

    // Only look at words whose length is len-1, len or len+1.
    // Binary search jumps straight to the first one.
    int i = firstWithLength(len - 1);
    while (i < sortedCount && (int)dict.words[sortedIds[i]].length() <= len + 1 && n < MAX_CAND) {
        int id = sortedIds[i];
        int dist = editDistance(w, dict.words[id]);
        if (dist <= 2) {
            cand[n] = id;
            // smaller distance wins, then the more frequent word wins
            keys[n] = dist * 1000000 - dict.freq[id];
            n++;
        }
        i++;
    }
    insertionSort(cand, keys, n);

    int keep = (n < MAX_FIXES) ? n : MAX_FIXES;
    for (int k = 0; k < keep; k++) out[k] = cand[k];
    return keep;
}

// ---------------------------------------------------------------
// File handling
// ---------------------------------------------------------------
void loadDictionary() {
    ifstream in("dictionary.txt");
    if (!in) { cout << "(dictionary.txt not found, starting empty)" << endl; return; }
    string line;
    while (getline(in, line)) {
        line = stripCR(line);
        int bar = line.find('|');
        if (bar == (int)string::npos) continue;               // bad line, skip it
        string w = line.substr(0, bar);
        int f = atoi(line.substr(bar + 1).c_str());
        if (!isPlainWord(w) || f <= 0) continue;              // bad line, skip it
        addWord(w, f);
    }
}

void saveDictionary() {
    ofstream out("dictionary.txt");
    for (int i = 0; i < dict.count; i++)
        out << dict.words[i] << "|" << dict.freq[i] << "\n";
}

// ===============================================================
//  PART 5: TYPING MODE
// ===============================================================

// Everything that belongs to one typing session lives here.
class Session {
public:
    Sentence sentence;       // the words typed so far
    ArrayStack undo;         // every accepted word (for /undo)
    LinkedStack redo;        // words that were undone (for /redo)
    ArrayQueue recent;       // last 5 words (for /recent)
    CircularList carousel;   // current completions or corrections
    int shown[3];            // the (up to) 3 suggestions on screen right now
    int shownCount;
    string pending;          // the word we are showing suggestions for ("" = none)

    Session() { shownCount = 0; pending = ""; }

    // prints the 3 suggestions the carousel is pointing at
    void showSuggestions() {
        shownCount = carousel.peek(shown);
        for (int i = 0; i < shownCount; i++)
            cout << (i + 1) << ") " << dict.words[shown[i]] << "  ";
        if (carousel.hasMore()) cout << "(n = more)  ";
        cout << "(Enter = keep \"" << pending << "\")" << endl;
    }

    // forget the suggestions
    void dropPending() {
        carousel.clear();
        shownCount = 0;
        pending = "";
    }

    // the user has decided on this word: add it to everything
    void accept(string w) {
        if (hashMap.find(w) == -1) {
            learnQueue.enqueue(w);              // brand new word, learn it on exit
            cout << "  (new word, I'll remember it)" << endl;
        }
        sentence.append(w);
        undo.push(w);
        redo.clear();                           // typing something new kills redo
        recent.enqueue(w);
        cout << "Sentence: ";
        sentence.printForward();
    }
};

// when /done is typed we learn from the sentence:
// every known word gets used one more time
void learnFromSentence(Sentence& s) {
    for (SentenceNode* p = s.head; p != NULL; p = p->next) {
        int id = hashMap.find(p->word);
        if (id != -1) dict.freq[id]++;
    }
}

void printHelp() {
    cout << "Type a word and press Enter. I'll finish it or fix it if I can." << endl;
    cout << "  1-3      pick a suggestion          n        show more suggestions" << endl;
    cout << "  Enter    keep the word as typed     /undo    remove the last word" << endl;
    cout << "  /redo    put it back                /show    print the sentence" << endl;
    cout << "  /reverse print it backwards         /recent  last 5 words" << endl;
    cout << "  /done    finish and learn           /help    this list" << endl;
}

void typeMode() {
    Session s;
    string line;

    printHelp();

    while (true) {
        cout << "Word: ";
        if (!getline(cin, line)) break;         // input ended
        line = stripCR(line);

        // ---- a number: pick one of the suggestions on screen ----
        if (line.length() == 1 && line[0] >= '1' && line[0] <= '3') {
            int k = line[0] - '1';
            if (s.pending != "" && k < s.shownCount) {
                string chosen = dict.words[s.shown[k]];
                s.dropPending();
                s.accept(chosen);
            } else {
                cout << "  No suggestion with that number." << endl;
            }
            continue;
        }

        // ---- just Enter: keep the word exactly as typed ----
        if (line == "") {
            if (s.pending != "") {
                string typed = s.pending;
                s.dropPending();
                s.accept(typed);
            }
            continue;
        }

        // ---- "n": show the next 3 suggestions (circular list wraps around) ----
        if (line == "n" && s.pending != "") {
            s.carousel.advance();
            cout << "  ";
            s.showSuggestions();
            continue;
        }

        // ---- commands start with a slash. They cancel any waiting suggestions ----
        if (line[0] == '/') {
            s.dropPending();
            if (line == "/undo") {
                string w = s.undo.pop();
                if (w == "") cout << "  Nothing to undo." << endl;
                else {
                    s.sentence.removeLast();
                    s.redo.push(w);
                    cout << "Sentence: "; s.sentence.printForward();
                }
            } else if (line == "/redo") {
                string w = s.redo.pop();
                if (w == "") cout << "  Nothing to redo." << endl;
                else {
                    s.sentence.append(w);
                    s.undo.push(w);
                    cout << "Sentence: "; s.sentence.printForward();
                }
            } else if (line == "/show") {
                cout << "Sentence: "; s.sentence.printForward();
            } else if (line == "/reverse") {
                cout << "Reversed: "; s.sentence.printBackward();
            } else if (line == "/recent") {
                cout << "Last words: "; s.recent.print();
            } else if (line == "/done") {
                learnFromSentence(s.sentence);
                cout << "Nice, I learned from that sentence." << endl;
                return;
            } else if (line == "/help") {
                printHelp();
            } else {
                cout << "  Unknown command. Try /help" << endl;
            }
            continue;
        }

        // ---- a normal word ----
        // If we were still waiting on the previous word, the user ignored our
        // hints and typed something new, so keep the old word as typed.
        if (s.pending != "") {
            string typed = s.pending;
            s.dropPending();
            s.accept(typed);
        }

        string w = cleanWord(line);
        if (w == "") { cout << "  Please type letters only." << endl; continue; }

        // 1) the word is already in the dictionary -> fine, just accept it
        if (hashMap.find(w) != -1) {
            s.accept(w);
            continue;
        }

        // 2) not in the dictionary. Is it the start of a longer word?
        int list[MAX_RESULTS];
        int n = getCompletions(w, list);
        string label = "Complete: ";
        if (n == 0) {
            // 3) nothing starts like that, so maybe it is a typo
            n = getCorrections(w, list);
            label = "Did you mean: ";
        }

        if (n == 0) {
            s.accept(w);                        // no idea what it is, keep it
        } else {
            for (int i = 0; i < n; i++) s.carousel.add(list[i]);
            s.pending = w;
            cout << "  " << label;
            s.showSuggestions();
        }
    }
}

// ===============================================================
//  PART 6: ADMIN MODE
// ===============================================================

void adminMode() {
    string pass;
    cout << "Admin password: ";
    getline(cin, pass);
    if (stripCR(pass) != ADMIN_PASSWORD) { cout << "Wrong password." << endl; return; }

    while (true) {
        cout << "\n--- Admin ---\n"
             << "1. Add a word\n2. Train from a text file\n3. Statistics\n"
             << "4. Timing test\n5. Back\nChoice: ";
        string c;
        if (!getline(cin, c)) return;
        c = stripCR(c);

        if (c == "1") {
            string w, f;
            cout << "Word: ";      getline(cin, w);
            cout << "Frequency: "; getline(cin, f);
            w = cleanWord(w);
            int freq = atoi(f.c_str());
            if (w == "" || freq <= 0) { cout << "Invalid input." << endl; continue; }
            if (addWord(w, freq) == -1) cout << "Dictionary is full." << endl;
            else { rebuildSorted(); cout << "Added \"" << w << "\"." << endl; }

        } else if (c == "2") {
            string name;
            cout << "Text file name: ";
            getline(cin, name);
            ifstream in(stripCR(name).c_str());
            if (!in) { cout << "Could not open that file." << endl; continue; }
            string token;
            int words = 0;
            while (in >> token) {                // reads one word at a time
                string w = cleanWord(token);
                if (w == "") continue;
                addWord(w, 1);                   // new word, or frequency + 1
                words++;
            }
            rebuildSorted();
            cout << "Trained on " << words << " words." << endl;

        } else if (c == "3") {
            cout << "Words: " << dict.count << endl;
            static int ids[MAX_WORDS];
            for (int i = 0; i < dict.count; i++) ids[i] = i;
            bubbleSort(ids, dict.count);
            cout << "Top 10 words: ";
            for (int i = 0; i < 10 && i < dict.count; i++)
                cout << dict.words[ids[i]] << "(" << dict.freq[ids[i]] << ") ";
            cout << endl;

        } else if (c == "4") {
            // Times the sort, completion and autocorrect so we can compare
            // with our big-O table in the report.
            const int RUNS = 100;
            int out[MAX_RESULTS];

            clock_t t = clock();
            for (int i = 0; i < RUNS; i++) rebuildSorted();
            double sortMs = (double)(clock() - t) / CLOCKS_PER_SEC * 1000.0 / RUNS;

            t = clock();
            for (int i = 0; i < RUNS; i++) getCompletions("pr", out);
            double compMs = (double)(clock() - t) / CLOCKS_PER_SEC * 1000.0 / RUNS;

            t = clock();
            for (int i = 0; i < RUNS; i++) getCorrections("recieve", out);
            double fixMs = (double)(clock() - t) / CLOCKS_PER_SEC * 1000.0 / RUNS;

            cout << "Dictionary size: " << dict.count << " words" << endl;
            cout << "Merge sort by length:   " << sortMs << " ms" << endl;
            cout << "Completion of \"pr\":     " << compMs << " ms" << endl;
            cout << "Autocorrect one word:   " << fixMs << " ms" << endl;

        } else if (c == "5") {
            return;
        }
    }
}

// ===============================================================
//  PART 7: MAIN
// ===============================================================
int main() {
    // start up: read the file, then sort the IDs by length for autocorrect
    loadDictionary();
    rebuildSorted();
    cout << "TypeAhead ready. " << dict.count << " words loaded." << endl;

    while (true) {
        cout << "\n=== TypeAhead ===\n1. Type\n2. Admin\n3. Exit\nChoice: ";
        string c;
        if (!getline(cin, c)) break;
        c = stripCR(c);
        if (c == "1") typeMode();
        else if (c == "2") adminMode();
        else if (c == "3") break;
    }

    // on exit: move every word waiting in the learn queue into the dictionary
    while (!learnQueue.isEmpty()) {
        string w = learnQueue.dequeue();
        addWord(w, 1);
    }
    saveDictionary();
    cout << "Saved. Bye!" << endl;
    // (we don't delete every node by hand; the OS frees the memory when we exit)
    return 0;
}
