CC      ?= gcc
CFLAGS  ?= -std=c11 -Wall -Wextra -Wpedantic -Werror -O1 -g -fsanitize=address,undefined
MT      := ../meshtastic

CRYPTO  := ../crypto
TESTS   := test_header test_aes

.PHONY: test clean
test: $(TESTS)
	@for t in $(TESTS); do echo "== $$t"; ./$$t || exit 1; done

test_header: test_header.c $(MT)/mt_header.c
	$(CC) $(CFLAGS) -o $@ $^

test_aes: test_aes.c $(CRYPTO)/aes.c
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^)

clean:
	rm -f $(TESTS)
