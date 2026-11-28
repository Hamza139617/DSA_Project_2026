#pragma once
#include<iostream>
#include <string>
using namespace std;


template <typename T>
class DynArray {
private:
	T* arr;
	int cap;
	int size;

public:
	DynArray() {
		cap = 4;                 // 4 matches the spec's example (4 -> 8)
		size = 0;
		arr = new T[cap];
	}

	void push(const T& data) {
		if (size >= cap) {
			T* bigger = new T[cap * 2];            // one new block, one copy
			for (int i = 0; i < size; i++) bigger[i] = arr[i];
			delete[] arr;
			arr = bigger;
			cap *= 2;
		}
		arr[size] = data;
		size++;
	}

	T& get(int i) {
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

	~DynArray() {
		
		delete[] arr;
	}
};


template <typename T>
class Stack {
private:

	DynArray<T> arr;

public:
	Stack() {
		arr = new DynArray<T>();
	}

	void push(const T& data) {
		arr->push(data);
	}

	T pop() {
		int index = arr->getSize();

		if(index == 0) throw "Stack::stack is currently empty";

		T data = arr->get(index - 1);

		arr->removeAt(index - 1);

		return data;

	}


};

template <typename T>
class RingQueue {

private:

	T* arr;
	int cap;
	int tail;
	int head;
	int count;

public:
	RingQueue() {
		cap = 4;
		tail = 0;
		head = 0;
		count = 0;

		arr = new T[cap];
	}


	// if count >= cap then resize
	// else if count < cap then increment add


	void push(T& data) {

		if (count >= cap) {
			T* temp = new T[cap * 2];
			
			if (head < tail) {
				for (int i = head; i < tail; i++) {
					temp[i - head] = arr[i];
				}
			}
			else if(head > tail){
				for (int i = head; i < cap; i++) {
					temp[i - head] = arr[i];
				}

				for (int i = 0; i < tail; i++) {
					temp[head + i] = arr[i];
				}
			}

			delete[] arr;
			arr = temp;

			cap *= 2;
			head = 0;
			tail = count;
		}

		arr[tail] = data;
		tail = (tail + 1) % cap;
		count++;

	}

	T pop() {
		if (tail == head || count == 0) return;

		T data = arr[head];
		head = (head + 1) % cap;
		return data;
	}

};


