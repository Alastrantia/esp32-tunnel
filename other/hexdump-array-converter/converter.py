# I am incredibly annoyed by having to manually add 0x and commas for all hexdumps, so 
import re


hexdump_string = """  00 00 00 00 09 00 00 00 00 00 00 00 01 00 01 00
  02 00 00 00 00 00 00 00 00 00 00 00 03 00 03 00
  01 00 00 00 02 00 00 00 97 54 e8 7f ec 95 16 f7
  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00""";
# I FORGOT THE 00000000: prrefixes!!!
hexdump_string = re.sub(r"^[^:\n]*:\s*", "", hexdump_string, flags=re.MULTILINE)

array_name = "union_details_error"
  
# combine it all into one giant "number"
hexdump_string = hexdump_string.replace("\n", "")
hexdump_string = hexdump_string.replace(" ", "")

c_string = f"unsigned char {array_name}[] = {{"
for char in range(1, len(hexdump_string), 2):
    if (char - 1) % 32 == 0:
        c_string += "\n    "
    current_byte = hexdump_string[char - 1] + hexdump_string[char]
    c_string += "0x" + current_byte
    if char != len(hexdump_string):
        c_string += ", "
    
c_string += "\n};"
print(c_string)