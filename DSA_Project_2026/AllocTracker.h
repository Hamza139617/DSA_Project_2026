#pragma once

long allocMade();
long allocFreed();
int printAllocReport();   // returns 0 if no leak, 1 if leak

// whenever in the assignment , the new keyword or the
// the delete keyword is going to be called , these are going to be called
// helping us in checking if there is any memory leakage or not
