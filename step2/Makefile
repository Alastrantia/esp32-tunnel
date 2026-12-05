CC_FLAGS = -Wall -Wextra -g -fsanitize=address -fno-omit-frame-pointer
CPP_VERSION = -std=c++17
MBEDTLS_FOLDER ?= /opt/homebrew/opt/mbedtls
MBEDTLS_FLAGS = -I $(MBEDTLS_FOLDER)/include/ -L $(MBEDTLS_FOLDER)/lib/ -ltfpsacrypto -lmbedtls -lmbedx509
RELEASE_MACOS_VERSION = -mmacosx-version-min=26.0

tls: tls.cpp hexdump.cpp hpack.cpp h2.cpp hexdump.h hpack.h h2.h
	clang++ $(CC_FLAGS) $(CPP_VERSION) -o tls tls.cpp hexdump.cpp hpack.cpp h2.cpp $(MBEDTLS_FLAGS) 

tests: tests.cpp hpack.cpp hpack.h
	clang++ $(CC_FLAGS) $(CPP_VERSION) -o tests tests.cpp hpack.cpp

clean:
	rm -rf tls tests tls.dSYM tests.dSYM

release: tls.cpp hexdump.cpp hpack.cpp h2.cpp hexdump.h hpack.h h2.h
	clang++ -O2 $(CPP_VERSION) $(RELEASE_MACOS_VERSION) -o tls tls.cpp hexdump.cpp hpack.cpp h2.cpp -I $(MBEDTLS_FOLDER)/include/ $(MBEDTLS_FOLDER)/lib/libmbedtls.a $(MBEDTLS_FOLDER)/lib/libmbedx509.a $(MBEDTLS_FOLDER)/lib/libtfpsacrypto.a
	oTool -L tls
