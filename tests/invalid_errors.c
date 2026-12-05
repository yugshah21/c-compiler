#include <stdio.h>

// Invalid Test: Missing semicolon, duplicate var, undeclared var, unmatched brace
int main() {
    int x = 10
    int x = 20;
    y = x + 5;
    char *s = "unterminated string;
    return 0;
