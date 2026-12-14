CC      ?= gcc
CFLAGS  ?= -std=c11 -Wall -Wextra -Wpedantic -Werror -O1 -g -fsanitize=address,undefined
MT      := ../meshtastic

TESTS   := test_header

.PHONY: test clean
test: $(TESTS)
	@for t in $(TESTS); do echo "== $$t"; ./$$t || exit 1; done

test_header: test_header.c $(MT)/mt_header.c
	$(CC) $(CFLAGS) -o $@ $^

clean:
	rm -f $(TESTS)
