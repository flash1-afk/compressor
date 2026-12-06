// A sieve over a byte array: 1 marks a prime, 0 marks a multiple.
public class Primes {
    static void sieve(byte[] mark, int n) {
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

    public static void main(String[] args) {
        byte[] mark = new byte[30];
        sieve(mark, 30);
        for (int i = 0; i < 30; i++) {
            if (mark[i] != 0) {
                System.out.println(i);
            }
        }
    }
}
