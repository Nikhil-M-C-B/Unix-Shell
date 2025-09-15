CC = gcc
CFLAGS = -std=c99 -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -Wall -Wextra -Werror -Wno-unused-parameter -fno-asm -Iinclude
DEBUGFLAGS = -g -O0 -DDEBUG
TARGET = shell.out
SRC_DIR = src
INC_DIR = include
OBJ_DIR = obj

# Source files
SRCS = $(wildcard $(SRC_DIR)/*.c)
OBJS = $(SRCS:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)
HEADERS = $(wildcard $(INC_DIR)/*.h)

# Default target
all: $(TARGET)

# Main executable
$(TARGET): $(OBJS) | $(OBJ_DIR)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)

# Object files
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c $(HEADERS) | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Create object directory
$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

# Debug build
debug: CFLAGS += $(DEBUGFLAGS)
debug: clean all

# Test target
test: $(TARGET)
	./shell.tcl

# Memory check with valgrind
memcheck: $(TARGET)
	valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./$(TARGET)

# Clean build artifacts
clean:
	rm -rf $(OBJ_DIR) $(TARGET) .test

# Clean and rebuild
rebuild: clean all

# Install dependencies (if any)
install-deps:
	@echo "Installing dependencies..."
	@which expect > /dev/null || (echo "Installing expect..."; sudo apt-get update && sudo apt-get install -y expect)

# Show help
help:
	@echo "Available targets:"
	@echo "  all       - Build the shell (default)"
	@echo "  debug     - Build with debug symbols"
	@echo "  test      - Run test suite"
	@echo "  memcheck  - Run with valgrind"
	@echo "  clean     - Clean build artifacts"
	@echo "  rebuild   - Clean and rebuild"
	@echo "  help      - Show this help"

.PHONY: all debug test memcheck clean rebuild install-deps help
