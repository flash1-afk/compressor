public class Abs {
    static int abs(int x) {
        if (x < 0) {
            return 0 - x;
        } else {
            return x;
        }
    }

    public static void main(String[] args) {
        int[] a = {3, 0, -8, 5};
        for (int i = 0; i < 4; i++) {
            System.out.println(abs(a[i]));
        }
    }
}
