CC_FLAGS = -Wall -Wextra -std=c++17 -g -fsanitize=address -fno-omit-frame-pointer
MBEDTLS_FOLDER ?= /opt/homebrew/opt/mbedtls
MBEDTLS_FLAGS = -I $(MBEDTLS_FOLDER)/include/ -L $(MBEDTLS_FOLDER)/lib/ -ltfpsacrypto -lmbedtls -lmbedx509

tls: tls.cpp hexdump.cpp hpack.cpp h2.cpp hexdump.h hpack.h h2.h
	clang++ $(CC_FLAGS) -o tls tls.cpp hexdump.cpp hpack.cpp h2.cpp $(MBEDTLS_FLAGS) 

tests: tests.cpp hpack.cpp hpack.h
	clang++ $(CC_FLAGS) -o tests tests.cpp hpack.cpp

clean:
	rm -rf tls tests tls.dSYM tests.dSYM