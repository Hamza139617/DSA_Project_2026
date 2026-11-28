#include <iostream>
#include "AllocTracker.h"
#include "Foundations.h"


int main() {

	{
		DynArray<int> tw;
		tw.push(1);
		tw.push(2);
		tw.push(3);
		tw.push(4);

	}

	return printAllocReport();
}