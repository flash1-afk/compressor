#include <iostream>
using namespace std;

int tick() {
    cout << 9 << "\n";
    return 1;
}

int main() {
    int x;
    x = 0 && tick();
    cout << x << "\n";
    x = 1 || tick();
    cout << x << "\n";
    return 0;
}
