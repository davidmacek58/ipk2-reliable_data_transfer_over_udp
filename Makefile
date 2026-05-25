CFLAGS=-std=c11 -Wall -Wextra -Werror -pedantic -D_DEFAULT_SOURCE

SRC=  src/ipk-rdt.c \
      src/client.c \
      src/server.c \
      src/tools.c \
      src/rdtProtocol.c

SRCH=src/client.h src/server.h src/ipk-rdt.h src/error.h

OBJ=$(SRC:.c=.o)

.PHONY: all clean NixDevShellName test tester

all: ipk-rdt

ipk-rdt: $(OBJ)
	gcc $(CFLAGS) $(OBJ) -o ipk-rdt
	@chmod +x ipk-rdt

src/%.o: src/%.c
	gcc $(CFLAGS) -c $< -o $@

tester: tests/tester.c
	gcc tests/tester.c -D_DEFAULT_SOURCE -o tester -lcriterion
	@chmod +x tester

test: ipk-rdt tester
	./tester --jobs 1

NixDevShellName: 
	@echo "c"

clean:
	rm -f $(OBJ) ipk-rdt 

zip: clean
	zip xmacekd00.zip -r src tests Makefile README.md CHANGELOG.md LICENSE UML_diagram
