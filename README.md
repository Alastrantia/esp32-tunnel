# h2-client
![Hackatime Badge](https://hackatime-badge.hackclub.com/U0CJKMW2HCN/esp32-tunnel)

a functional HTTP/2 client written in C++ with mbedTLS and POSIX sockets :)
I will continue developing on this branch while `main` is under review for PHANTOM so I don't break anything

### Demo
<details>
<summary>Program Output Screenshot with annotations</summary>

![Explanation_Image](console-output-explanation.png)
</details>


### This repository contains:
- `step0/`,  `step1/` and `step2/` folder with the work split into parts, where
    - step0 contains a simple hexdump CLI utility tool
    - step1 has a HTTP/1.1 Client without TLS
    - step2 contains the majority of the actual project, **the HTTP/2 client with mbedTLS**
- python scripts in `other/` that were used to generate `huffman_table.h` and `static_table.h` by regex-parsing the RFC
- `step2/tests.cpp` to test if the dynamic table functions correctly using the examples from the RFC appendix

### HTTP/2 client features 
<details>
<summary> Click to expand </summary>

- does a DNS lookup via getaddrinfo() from `<netdb.h>`
- opens a TCP socket to example.com on port 443
- completes a TLS handshake, including checking the certificate chain's validity against `certs/root.pem`, the root cert where the `example.com` chain ends (`SSL.com TLS ECC Root CA 2022`), also announcing HTTP/2 will run over this connection with **ALPN**
- sends the 24-Byte HTTP/2 connection preface and an empty SETTINGS frame
- sends a minimal HPACK-encoded block of (pseudo-)headers in a HEADERS frame
- waits for the server's SETTINGS frame to send back an empty one with the ACK flag set
- receives server data in a loop, parsing any received frames and printing their hexdumps, which is why console output can be a bit messy
- decodes any HEADERS frames received from the peer, including:
    - parsing prefix integers of any size
    - support for huffman-encoded string literals
    - a static table with 61 header name and value fields
    - keeping a dynamic table at all times, adding header fields with incremental indexing to it, throwing out old data and changing its size when the peer says so

</details>


### Download:
Go to the RELEASES section to download the executable\
**ONLY FOR macOS ON APPLE SILICON, ONLY FOR VERSION 26.0 AND UP**\
after unpacking the ZIP, open a new terminal window in the unzipped folder and run this:
```
xattr -d com.apple.quarantine tls
```
(You need to trust the program because I don't have a paid Apple Developer account. If you don't want to, build yourself as described below.)

to actually start the program, run:
```
./tls
```

Note: The program keeps running even after the server finished their response. Just close it with Ctrl+C.

### How to build yourself:
There is a Makefile in step2/, **Please be aware that it assumes you are on an Apple Silicon macOS computer using clang!**

> [!CAUTION]
> The project uses mbedTLS v4.x, while many linux distros ship 2.x/3.x versions, you will **NEED** version 4.x to build this!\
> The file contains an `MBEDTLS_FOLDER` variable that is set to `/opt/homebrew/opt/mbedtls` by default, if your installation is elsewhere, **please** override it!\
> **This will not work on Windows!** It uses header files that are EXCLUSIVE to macOS and linux, such as:
> `arpa/inet.h`, `netdb.h`, `unistd.h`!

<mark>If you read those disclaimers</mark> (and adjusted the Makefile), you can run:
```
cd step2 && make && ./tls
```
from the root of the cloned project to compile and run the HTTP/2 client.

similarly, you can use ```make tests``` to compile the dynamic table test program,
and ```make clean``` to remove any files created by compilation.


### Plans
- Minimal Cap'n Proto implementation for cloudflare tunnels,
- Connecting to the cloudflare edge like `cloudflared` does
- Porting to ESP32 with ESP-IDF so the board can keep an outbound connection and serve data to people who only ever connect to cloudflare,
with no port forwarding or DynDNS, allowing you to expose your mini web servers to the internet safely and behind CGNAT!
- Translate program outputs to english: it's much cleaner. I dont't know why I made all commit messages and comments in the code in english, and only had the actual console outputs in german.

### Potentially useful resources:
- https://www.rfc-editor.org/rfc/rfc9113.html (HTTP/2 standard)
- https://www.rfc-editor.org/info/rfc7541/ (HPACK standard)
- https://mbed-tls.readthedocs.io/en/latest/getting_started/ (mbedTLS documentation)

### Why I made this
I wanted to implement a `cloudflared`-like client for the ESP32, and it **uses HTTP/2** (or QUIC, but.. no)\
The official binary is made for Desktop OSs and written in Go, so it can't run on an embedded device with 320KB RAM\
\
For context, cloudflare's tunnels allow you to keep an outbound connection to the Cloudflare Edge, where your users go, instead of letting users open connections to you directly. Cloudflare sits between you and them and they act as a dumb (or not so dumb) HTTP pipe. The advantage of this is that you do not need to deal with port forwarding (especially behind **CGNAT/DS-Lite**), DynDNS on changing residential IPs, or whitelisting cloudflare IP ranges\
\
Ideally, this would be a simple to use library that "Just works" and can expose your local mini web servers to the internet safely, e.g. Sensor Information / Control Dashboards. (And take advantage of Cloudflare Access, their DDoS protection and more)
