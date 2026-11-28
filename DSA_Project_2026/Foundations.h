#pragma once
#include <iostream>
using namespace std;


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
	T pop();
	~DynArray();
};

