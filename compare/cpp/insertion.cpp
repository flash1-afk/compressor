#include <iostream>
using namespace std;

void sort(int a[], int n) {
    int key, j;
    for (int i = 1; i < n; i++) {
        key = a[i];
        j = i - 1;
        while (j >= 0 && a[j] > key) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = key;
    }
}

int main() {
    int a[6] = {5, 2, 4, 6, 1, 3};
    sort(a, 6);
    for (int i = 0; i < 6; i++) {
        cout << a[i] << "\n";
    }
    return 0;
}
