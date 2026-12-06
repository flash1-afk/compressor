// Greatest common divisor, then the least common multiple built from it.
public class Gcd {
    static int gcd(int p, int q) {
        int t;
        while (q != 0) {
            t = q;
            q = p % q;
            p = t;
        }
        return p;
    }

    static int lcm(int p, int q) {
        return p / gcd(p, q) * q;
    }

    public static void main(String[] args) {
        System.out.println(gcd(48, 18));
        System.out.println(gcd(17, 5));
        System.out.println(lcm(4, 6));
    }
}
