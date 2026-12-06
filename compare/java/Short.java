public class Short {
    static int tick() {
        System.out.println(9);
        return 1;
    }

    public static void main(String[] args) {
        int x;
        x = (0 != 0 && tick() != 0) ? 1 : 0;
        System.out.println(x);
        x = (1 != 0 || tick() != 0) ? 1 : 0;
        System.out.println(x);
    }
}
