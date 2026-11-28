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
