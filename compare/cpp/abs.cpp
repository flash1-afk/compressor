#include <iostream>
using namespace std;

int absolute(int x) {
    if (x < 0) {
        return 0 - x;
    } else {
        return x;
    }
}

int main() {
    int a[4] = {3, 0, -8, 5};
    for (int i = 0; i < 4; i++) {
        cout << absolute(a[i]) << "\n";
    }
    return 0;
}
