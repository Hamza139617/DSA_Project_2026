#pragma once
#include <string>


// this file consists of all of the basic datastructures 
template <typename T>
void swapValues(T& a, T& b) {
    T temp = a;
    a = b;
    b = temp;
}

inline unsigned int hashId(const unsigned long long& id) {
    return static_cast<unsigned int>(id * 2654435761ULL);
}

inline unsigned int hashString(const std::string& text) {
    unsigned int h = 2166136261u;
    for (int i = 0; i < static_cast<int>(text.size()); i++) {
        h ^= static_cast<unsigned char>(text[i]);
        h *= 16777619u;
    }
    return h;
}

template <typename T> // dynamic array growing at runtime
class DynArray {
private:
    T* arr;
    int cap;
    int size;

public:
    DynArray() : arr(new T[4]), cap(4), size(0) {}

    DynArray(const DynArray& other) : arr(new T[other.cap]), cap(other.cap), size(other.size) {
        for (int i = 0; i < size; i++) arr[i] = other.arr[i];
    }

    DynArray& operator=(const DynArray& other) {
        if (this == &other) return *this;
        DynArray fresh(other);
        swapValues(arr, fresh.arr);
        swapValues(cap, fresh.cap);
        swapValues(size, fresh.size);
        return *this;
    }

    void push(const T& data) {
        if (size >= cap) {
            T* bigger = new T[cap * 2];
            for (int i = 0; i < size; i++) bigger[i] = arr[i];
            bigger[size] = data;
            delete[] arr;
            arr = bigger;
            cap *= 2;
        }
        else arr[size] = data;
        size++;
    }

    T& get(int i) {
        if (i < 0 || i >= size) throw "DynArray::get index out of range";
        return arr[i];
    }

    const T& get(int i) const {
        if (i < 0 || i >= size) throw "DynArray::get index out of range";
        return arr[i];
    }

    int getSize() const { return size; }
    int getCap() const { return cap; }

    void removeAt(int i) {
        if (i < 0 || i >= size) throw "DynArray::removeAt index out of range";
        for (int pos = i; pos < size - 1; pos++) arr[pos] = arr[pos + 1];
        size--;
    }

    ~DynArray() { delete[] arr; }
};

template <typename T>
class Stack {
private:
    DynArray<T> arr;
public:
    void push(const T& data) { arr.push(data); }
    T pop() {
        int index = arr.getSize();
        if (index == 0) throw "Stack::stack is currently empty";
        T data = arr.get(index - 1);
        arr.removeAt(index - 1);
        return data;
    }
    T& top() { return arr.get(arr.getSize() - 1); }
    const T& top() const { return arr.get(arr.getSize() - 1); }
    bool empty() const { return arr.getSize() == 0; }
    int getSize() const { return arr.getSize(); }
};

template <typename T>
class RingQueue {
private:
    T* arr;
    int cap, head, count;
public:
    RingQueue() : arr(new T[4]), cap(4), head(0), count(0) {}
    RingQueue(const RingQueue& other) : arr(new T[other.cap]), cap(other.cap), head(0), count(other.count) {
        for (int i = 0; i < count; i++) arr[i] = other.arr[(other.head + i) % other.cap];
    }
    RingQueue& operator=(const RingQueue& other) {
        if (this == &other) return *this;
        RingQueue fresh(other);
        swap(fresh);
        return *this;
    }
    void swap(RingQueue& other) {
        swapValues(arr, other.arr);
        swapValues(cap, other.cap);
        swapValues(head, other.head);
        swapValues(count, other.count);
    }
    void push(const T& data) {
        if (count >= cap) {
            T* bigger = new T[cap * 2];
            for (int i = 0; i < count; i++) bigger[i] = arr[(head + i) % cap];
            bigger[count] = data;
            delete[] arr;
            arr = bigger;
            cap *= 2;
            head = 0;
        }
        else arr[(head + count) % cap] = data;
        count++;
    }
    T pop() {
        if (count == 0) throw "RingQueue::pop queue is empty";
        T data = arr[head];
        head = (head + 1) % cap;
        count--;
        return data;
    }
    T& get(int i) {
        if (i < 0 || i >= count) throw "RingQueue::get index out of range";
        return arr[(head + i) % cap];
    }
    const T& get(int i) const {
        if (i < 0 || i >= count) throw "RingQueue::get index out of range";
        return arr[(head + i) % cap];
    }
    bool empty() const { return count == 0; }
    int getSize() const { return count; }
    int getCap() const { return cap; }
    int getHead() const { return head; }
    ~RingQueue() { delete[] arr; }
};

template <typename K, typename V>
class HashMap { 
private:
    struct Node {
        K key;
        V value;
        Node* next;
        Node(const K& k, const V& v) : key(k), value(v), next(nullptr) {}
    };
    Node** table;
    int bucketCount, size;
    unsigned int (*hashFn)(const K&);

    int bucketOf(const K& key, int count) const {
        return static_cast<int>(hashFn(key) % static_cast<unsigned int>(count));
    }
    Node** makeTable(int count) { return new Node * [count](); }
    void appendToChain(Node** t, int count, Node* node) {
        int b = bucketOf(node->key, count);
        node->next = nullptr;
        if (t[b] == nullptr) { t[b] = node; return; }
        Node* tail = t[b];
        while (tail->next != nullptr) tail = tail->next;
        tail->next = node;
    }
    void rehash() {
        int newCount = bucketCount * 2;
        Node** newTable = makeTable(newCount);
        Node** tails = new Node * [newCount]();
        for (int b = 0; b < bucketCount; b++) {
            Node* cur = table[b];
            while (cur != nullptr) {
                Node* nextNode = cur->next;
                int index = bucketOf(cur->key, newCount);
                cur->next = nullptr;
                if (tails[index] == nullptr) newTable[index] = cur;
                else tails[index]->next = cur;
                tails[index] = cur;
                cur = nextNode;
            }
        }
        delete[] tails;
        delete[] table;
        table = newTable;
        bucketCount = newCount;
    }
    void clearAll() {
        for (int b = 0; b < bucketCount; b++) {
            Node* cur = table[b];
            while (cur != nullptr) {
                Node* nextNode = cur->next;
                delete cur;
                cur = nextNode;
            }
        }
        delete[] table;
    }
    void copyFrom(const HashMap& other) {
        hashFn = other.hashFn;
        bucketCount = other.bucketCount;
        size = other.size;
        table = makeTable(bucketCount);
        for (int b = 0; b < bucketCount; b++) {
            Node** next = &table[b];
            for (Node* cur = other.table[b]; cur != nullptr; cur = cur->next) {
                *next = new Node(cur->key, cur->value);
                next = &(*next)->next;
            }
        }
    }
public:
    HashMap(unsigned int (*fn)(const K&)) : table(makeTable(8)), bucketCount(8), size(0), hashFn(fn) {}
    HashMap(const HashMap& other) { copyFrom(other); }
    HashMap& operator=(const HashMap& other) {
        if (this == &other) return *this;
        HashMap fresh(other);
        swapValues(table, fresh.table);
        swapValues(bucketCount, fresh.bucketCount);
        swapValues(size, fresh.size);
        swapValues(hashFn, fresh.hashFn);
        return *this;
    }
    ~HashMap() { clearAll(); }
    V* find(const K& key) {
        Node* cur = table[bucketOf(key, bucketCount)];
        while (cur != nullptr) {
            if (cur->key == key) return &cur->value;
            cur = cur->next;
        }
        return nullptr;
    }
    const V* find(const K& key) const {
        const Node* cur = table[bucketOf(key, bucketCount)];
        while (cur != nullptr) {
            if (cur->key == key) return &cur->value;
            cur = cur->next;
        }
        return nullptr;
    }
    bool contains(const K& key) const { return find(key) != nullptr; }
    void insert(const K& key, const V& value) {
        V* existing = find(key);
        if (existing != nullptr) { *existing = value; return; }
        appendToChain(table, bucketCount, new Node(key, value));
        size++;
        if (size * 4 > bucketCount * 3) rehash();
    }
    bool remove(const K& key) {
        int b = bucketOf(key, bucketCount);
        Node* prev = nullptr;
        Node* cur = table[b];
        while (cur != nullptr) {
            if (cur->key == key) {
                if (prev == nullptr) table[b] = cur->next;
                else prev->next = cur->next;
                delete cur;
                size--;
                return true;
            }
            prev = cur;
            cur = cur->next;
        }
        return false;
    }
    void collectKeys(DynArray<K>& out) const {
        for (int b = 0; b < bucketCount; b++)
            for (Node* cur = table[b]; cur != nullptr; cur = cur->next) out.push(cur->key);
    }
    void collectValues(DynArray<V>& out) const {
        for (int b = 0; b < bucketCount; b++)
            for (Node* cur = table[b]; cur != nullptr; cur = cur->next) out.push(cur->value);
    }
    int getSize() const { return size; }
    int getBucketCount() const { return bucketCount; }
};

template <typename T>
class MinHeap {
private:
    DynArray<T> items;
    int limit;
    bool (*smaller)(const T&, const T&);
    void siftUp(int i) {
        while (i > 0) {
            int parent = (i - 1) / 2;
            if (!smaller(items.get(i), items.get(parent))) break;
            swapValues(items.get(i), items.get(parent));
            i = parent;
        }
    }
    void siftDown(int i) {
        int count = items.getSize();
        while (true) {
            int smallest = i;
            int left = 2 * i + 1, right = 2 * i + 2;
            if (left < count && smaller(items.get(left), items.get(smallest))) smallest = left;
            if (right < count && smaller(items.get(right), items.get(smallest))) smallest = right;
            if (smallest == i) break;
            swapValues(items.get(i), items.get(smallest));
            i = smallest;
        }
    }
public:
    MinHeap(int k, bool (*fn)(const T&, const T&)) : limit(k), smaller(fn) {}
    void offer(const T& item) {
        if (limit <= 0) return;
        if (items.getSize() < limit) { items.push(item); siftUp(items.getSize() - 1); }
        else if (smaller(items.get(0), item)) { items.get(0) = item; siftDown(0); }
    }
    T popMin() {
        if (items.getSize() == 0) throw "MinHeap::popMin heap is empty";
        T top = items.get(0);
        int last = items.getSize() - 1;
        items.get(0) = items.get(last);
        items.removeAt(last);
        if (items.getSize() > 0) siftDown(0);
        return top;
    }
    T& peekMin() { return items.get(0); }
    const T& peekMin() const { return items.get(0); }
    bool empty() const { return items.getSize() == 0; }
    int getSize() const { return items.getSize(); }
};

inline char toLowerChar(char c) {
    if (c >= 'A' && c <= 'Z') return static_cast<char>(c + 32);
    return c;
}
inline int compareIgnoreCase(const std::string& a, const std::string& b) {
    int n = static_cast<int>(a.size() < b.size() ? a.size() : b.size());
    for (int i = 0; i < n; i++) {
        char x = toLowerChar(a[i]), y = toLowerChar(b[i]);
        if (x != y) return x < y ? -1 : 1;
    }
    if (a.size() == b.size()) return 0;
    return a.size() < b.size() ? -1 : 1;
}

template <typename T>
void mergeRanges(T* arr, T* temp, int left, int mid, int right, bool (*before)(const T&, const T&)) {
    int i = left, j = mid, k = left;
    while (i < mid && j < right) {
        if (before(arr[j], arr[i])) temp[k++] = arr[j++];
        else temp[k++] = arr[i++];
    }
    while (i < mid) temp[k++] = arr[i++];
    while (j < right) temp[k++] = arr[j++];
    for (int x = left; x < right; x++) arr[x] = temp[x];
}
template <typename T>
void sortRange(T* arr, T* temp, int left, int right, bool (*before)(const T&, const T&)) {
    if (right - left < 2) return;
    int mid = left + (right - left) / 2;
    sortRange(arr, temp, left, mid, before);
    sortRange(arr, temp, mid, right, before);
    mergeRanges(arr, temp, left, mid, right, before);
}
template <typename T>
void stableSort(T* arr, int n, bool (*before)(const T&, const T&)) {
    if (n < 2) return;
    T* temp = new T[n];
    sortRange(arr, temp, 0, n, before);
    delete[] temp;
}
template <typename T>
void stableSort(DynArray<T>& list, bool (*before)(const T&, const T&)) {
    if (list.getSize() < 2) return;
    stableSort(&list.get(0), list.getSize(), before);
}
// this data structures are the pure backbone of this whole project