#include "Foundations.h"
#include <iostream>
#include "AllocTracker.h"
using namespace std;

template <typename T>
DynArray<T>::DynArray() {
	cap = 5;
	size = 0;

	arr = new T[cap];

}

template <typename T>
void DynArray<T>::push(T data) {

	if (size >= cap) {
		// double the size
		T* temp = new T[cap];
		for (int i = 0; i < size; i++) {
			temp[i] = arr[i];
		}

		cap *= 2;

		delete[] arr;

		arr = new T[cap];

		for (int i = 0; i < size; i++) {
			arr[i] = temp[i];
		}

		delete[] temp;
	}

	arr[size] = data;
	size++;

}

template <typename T>
T& DynArray<T>::get(int i) {
	if (i < 0 || i > size || size == 0) return T{};

	return arr[i];
}

template <typename T>
int DynArray<T>::getSize() const {
	return size;
}

template <typename T>
void DynArray<T>::removeAt(int i) {
	if (i < 0 || i > size || size == 0) return;


	for (int pos = i; pos < size; pos++) { // for taking the elemenet on the right and putting it on the position , repeating this until the last element
		arr[pos] = arr[pos + 1];
	}

	size--;

}


template <typename T>
DynArray<T>::~DynArray() {
	delete[] arr;
	size = 0;
	cap = 0;
}