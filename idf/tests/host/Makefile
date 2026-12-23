CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -g

IDF_DIR := ../..
INCLUDES := \
	-I$(IDF_DIR)/components/core/include \
	-I$(IDF_DIR)/components/notify/include

SRCS := \
	test_main.c \
	$(IDF_DIR)/components/core/src/sbuf.c \
	$(IDF_DIR)/components/core/src/rules.c \
	$(IDF_DIR)/components/notify/src/push_template.c

BIN := test_runner

.PHONY: test clean

test: $(BIN)
	./$(BIN)

$(BIN): $(SRCS)
	$(CC) $(CFLAGS) $(INCLUDES) $(SRCS) -o $(BIN)

clean:
	rm -f $(BIN)
