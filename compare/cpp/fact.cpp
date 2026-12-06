#include <iostream>
using namespace std;

int fact(int n) {
    if (n < 2) {
        return 1;
    } else {
        return n * fact(n - 1);
    }
}

int main() {
    cout << fact(6) << "\n";
    return 0;
}
