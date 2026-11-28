#pragma once


// this is basically for the creation of the basic data structures such as the dynamic array 
// as well as the stack and also the rest.

template <typename T>
class DynArray {
private:
	T* arr;
	int cap;
	int size;

public:
	DynArray();
	
	void push(T data);
	T& get(int i);
	int getSize() const;
	void remmoveAt(int i);
	~DynArray();
};

template <class T> 
class RingQueue {
private:
	T* arr;
	int cap;
	int size;

public:
	void push(const T&);
	T pop();
	T& get(int i);
	int getSize() const;
};


template <class T>
class Stack {
private:
	DynArray<T>* arr;
	

public:
	void push(const T&);
	void pop();
	T& top();
	bool empty() const;


};

