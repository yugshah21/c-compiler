#include <stdio.h>

// Valid Test 1: Arithmetic & Three Address Code
int main() {
    int b = 4;
    int c = 5;
    int d = 6;
    int a = 0;
    a = b + c * d;
    printf("a = %d\n", a);
    return 0;
}
