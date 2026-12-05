CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -O2 -Iinclude
SRCS = src/common.c src/lexer.c src/symtab.c src/parser.c src/semantic.c src/ir.c src/vm.c src/json_out.c src/main.c
TARGET = cinc.exe

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET)

clean:
	del /Q $(TARGET) 2>nul || rm -f $(TARGET)
