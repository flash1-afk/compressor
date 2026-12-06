// Greatest common divisor, then the least common multiple built from it.
#include <iostream>
using namespace std;

int gcd(int p, int q) {
    int t;
    while (q != 0) {
        t = q;
        q = p % q;
        p = t;
    }
    return p;
}

int lcm(int p, int q) {
    return p / gcd(p, q) * q;
}

int main() {
    cout << gcd(48, 18) << "\n";
    cout << gcd(17, 5) << "\n";
    cout << lcm(4, 6) << "\n";
    return 0;
}
