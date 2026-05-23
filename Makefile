# ═══════════════════════════════════════════════════════════
# CryptoFlow - Parallel File Encryption Pipeline
# Makefile
# ═══════════════════════════════════════════════════════════

CC       = gcc
CFLAGS   = -Wall -Wextra -Werror -std=c11 -D_GNU_SOURCE -O2
LDFLAGS  = -lpthread

# Source files
SRCDIR   = .
SOURCES  = main.c config.c crypto.c ipc.c sync.c worker.c benchmark.c
OBJECTS  = $(SOURCES:.c=.o)
TARGET   = cryptoflow

# ═══════════════════════════════════════════════════════════
# Targets
# ═══════════════════════════════════════════════════════════

.PHONY: all clean test demo benchmark philosophers barber help

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
	@echo ""
	@echo "╔══════════════════════════════════════════════════════════╗"
	@echo "║         CryptoFlow compiled successfully!                ║"
	@echo "╚══════════════════════════════════════════════════════════╝"
	@echo ""
	@echo "Usage: ./cryptoflow -i <input_file> [OPTIONS]"
	@echo "Help:  ./cryptoflow -h"
	@echo ""

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

# ═══════════════════════════════════════════════════════════
# Quick-run targets
# ═══════════════════════════════════════════════════════════

# Create a test file
test_file:
	dd if=/dev/urandom of=testfile.bin bs=1024 count=1024 2>/dev/null
	@echo "Created testfile.bin (1 MB)"

# Encrypt a test file with 4 processes x 2 threads
test: $(TARGET) test_file
	@echo "Running encryption test..."
	./$(TARGET) -i testfile.bin -p 4 -t 2 -v

# Decrypt back
test_decrypt: $(TARGET)
	@echo "Running decryption test..."
	./$(TARGET) -i testfile.bin.enc -d -o testfile_dec.bin -p 4 -t 2 -v

# Verify integrity
verify: $(TARGET) test_decrypt
	@echo "Comparing files..."
	diff testfile.bin testfile_dec.bin && echo "SUCCESS: Files match!" || echo "FAILURE: Files differ!"

# Run full benchmark suite
benchmark: $(TARGET) test_file
	./$(TARGET) -i testfile.bin -b

# Run Dining Philosophers demo
philosophers: $(TARGET)
	./$(TARGET) -P

# Run Sleeping Barber demo
barber: $(TARGET)
	./$(TARGET) -B 4

# Run both demos
demo: philosophers barber

# ═══════════════════════════════════════════════════════════
# Cleanup
# ═══════════════════════════════════════════════════════════

clean:
	rm -f $(OBJECTS) $(TARGET)
	rm -f testfile.bin testfile.bin.enc testfile_dec.bin
	rm -f benchmark_results.csv
	rm -f *.enc *.dec
	@echo "Cleaned up build artifacts and test files"

help:
	@echo "CryptoFlow - Available make targets:"
	@echo ""
	@echo "  all           Compile the project (default)"
	@echo "  test_file     Create a 1MB test file"
	@echo "  test          Encrypt test file (4 processes x 2 threads)"
	@echo "  test_decrypt  Decrypt the encrypted file"
	@echo "  verify        Verify decrypted file matches original"
	@echo "  benchmark     Run full benchmark suite"
	@echo "  philosophers  Run Dining Philosophers demo"
	@echo "  barber        Run Sleeping Barber demo"
	@echo "  demo          Run both synchronization demos"
	@echo "  clean         Remove all build artifacts"
	@echo "  help          Show this help"
