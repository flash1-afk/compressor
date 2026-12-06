public class Merge {
    static void merge(int[] a, int[] L, int[] R, int l, int m, int r) {
        int n1, n2, i, j, k;
        n1 = m - l + 1;
        n2 = r - m;
        for (i = 0; i < n1; i++) {
            L[i] = a[l + i];
        }
        for (j = 0; j < n2; j++) {
            R[j] = a[m + 1 + j];
        }
        i = 0;
        j = 0;
        k = l;
        while (i < n1 && j < n2) {
            if (L[i] <= R[j]) {
                a[k] = L[i];
                i++;
            } else {
                a[k] = R[j];
                j++;
            }
            k++;
        }
        while (i < n1) {
            a[k] = L[i];
            i++;
            k++;
        }
        while (j < n2) {
            a[k] = R[j];
            j++;
            k++;
        }
    }

    static void msort(int[] a, int[] L, int[] R, int l, int r) {
        int m;
        if (l < r) {
            m = l + (r - l) / 2;
            msort(a, L, R, l, m);
            msort(a, L, R, m + 1, r);
            merge(a, L, R, l, m, r);
        }
    }

    public static void main(String[] args) {
        int[] a = {5, 2, 4, 6, 1, 3};
        int[] L = new int[6];
        int[] R = new int[6];
        msort(a, L, R, 0, 5);
        for (int i = 0; i < 6; i++) {
            System.out.println(a[i]);
        }
    }
}
