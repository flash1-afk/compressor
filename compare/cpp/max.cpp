// Find the largest number in an array.
#include <iostream>
using namespace std;

int max(int a[], int n) {
    int m;
    m = a[0];
    for (int i = 1; i < n; i++) {
        if (a[i] > m) {
            m = a[i];
        }
    }
    return m;
}

int main() {
    int a[7] = {12, -5, 417, 3, 47, 0, 19};
    cout << max(a, 7) << "\n";
    return 0;
}
