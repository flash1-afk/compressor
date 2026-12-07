# Running Compressor on Linux (Ubuntu / Debian)

Open a terminal inside the copied `compressor` folder, then:

## 1. Install the tools (once)

```
sudo apt update
sudo apt install -y build-essential flex bison clang llvm python3 default-jdk
```

Phase 2 needs clang 15 or newer. Check with `clang --version`.
On Ubuntu 22.04 (clang 14) also run:

```
sudo apt install -y clang-15 llvm-15
```

## 2. Build (always clean first: the folder may hold Windows files)

```
make clean
make
```

## 3. Run

```
./compressor-run examples/merge.cpr          # Phase 1: interpret
./compressor examples/merge.cpr -o merge.ll  # Phase 2: write LLVM IR
clang merge.ll -o merge                      # (clang-15 on Ubuntu 22.04)
./merge
```

## 4. Test everything

```
bash run_tests.sh
```

Expected last line: `18 passed, 0 failed` (27 if `lli` is installed).

## 5. Web interface (optional)

```
python3 ui/server.py
```

Then open http://localhost:8765 in a browser. "Compare languages" shows the
Compressor, Java and C++ files side by side with their sizes.
