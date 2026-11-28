# this is genuinely so insanely sadistic

import requests
import re
import sys

rfc = requests.get("https://www.rfc-editor.org/rfc/rfc7541.txt")


# what if they change their RFC?
start_string = """ len
        sym              aligned to MSB                aligned   in
                                                       to LSB   bits"""
                                                       
appendix_start = rfc.text.find(start_string) + len(start_string)
appendix_end = rfc.text.find("Appendix C.  Examples")

regex = r"\((\s*\d+)\)\s\s[\|01]+\s+\b([0-9a-fA-F]+)\b.*\[\s*(\d+)\]"

text = rfc.text[appendix_start:appendix_end]
matched_values = re.findall(regex, text, re.MULTILINE)

print(f"length: {len(matched_values)}")
if not len(matched_values) == 257:
    print("länge der huffman-tabelle nicht 257!!! parser-fehler!")
    sys.exit(1)
    
def integify_indices(element):
    return (int(element[0]),) + element[1:]

matched_values = list(map(integify_indices, matched_values))
matched_values.sort() # sort in ascending order so it starts at 0 and ends at 256
    
for i in range(len(matched_values)):
    if not matched_values[i][0] == i:
        print(f"indizes kaputt! {matched_values[i]} sollte index {i} haben, hat aber {matched_values[i][0]}")
        sys.exit(1)



header_file = """#pragma once
#include <cstdint>

struct Huffman_Code {
    uint32_t code;
    uint8_t code_length;
};

const Huffman_Code huffman_table[] = {\n"""

for line in matched_values:
    newline = (f"   {{0x{line[1]}, {line[2]}}},")
    if line[0] < 127 and line[0] > 31:
         newline += f" /* ASCII: {chr(line[0])} */"
    header_file += newline + "\n"

header_file += "};"

with open("../../step2/huffman_table.h", "w") as f:
    f.write(header_file)
    
print(header_file)
