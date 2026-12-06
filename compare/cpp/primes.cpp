// A sieve over a byte array: 1 marks a prime, 0 marks a multiple.
#include <iostream>
using namespace std;

void sieve(signed char mark[], int n) {
    int j;
    for (int i = 0; i < n; i++) {
        mark[i] = 1;
    }
    mark[0] = 0;
    mark[1] = 0;
    for (int i = 2; i < n; i++) {
        if (mark[i] != 0) {
            j = i * i;
            while (j < n) {
                mark[j] = 0;
                j = j + i;
            }
        }
    }
}

int main() {
    signed char mark[30];
    sieve(mark, 30);
    for (int i = 0; i < 30; i++) {
        if (mark[i] != 0) {
            cout << i << "\n";
        }
    }
    return 0;
}
