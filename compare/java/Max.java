// Find the largest number in an array.
public class Max {
    static int max(int[] a, int n) {
        int m;
        m = a[0];
        for (int i = 1; i < n; i++) {
            if (a[i] > m) {
                m = a[i];
            }
        }
        return m;
    }

    public static void main(String[] args) {
        int[] a = {12, -5, 417, 3, 47, 0, 19};
        System.out.println(max(a, 7));
    }
}
