# i know there is duplicate code for fetching the RFC document, but why would anyone deduplicate this
import requests
import re
import sys

rfc = requests.get("https://www.rfc-editor.org/rfc/rfc7541.txt")
                                                       
appendix_start = rfc.text.find("| Header Value  |") + len("| Header Value  |")
appendix_end = rfc.text.find("    Table 1: Static Table Entries")
cut_text = rfc.text[appendix_start:appendix_end]

regex = r"\s*\|\s(\d+)\s+\|\s([^\s|]+)\s*\|\s([^|]+)"

matched_values = re.findall(regex, cut_text, re.MULTILINE)

print(f"length: {len(matched_values)}")
if not len(matched_values) == 61:
    print("länge der statischen tabelle nicht 61!!! parser-fehler!")
    sys.exit(1)

# turn first elements in every tuple into integer and remove trailing spaces on header default values
# i had to do this JUST FOR gzip, deflate! buh!
def cleanup(element):
    return (int(element[0]),) + (element[1],) + (element[2].rstrip(),) 

matched_values = list(map(cleanup, matched_values))
matched_values.sort()

# here, the first header has "index" 1, meaning everything is offset by one
for i in range(len(matched_values)):
    if not matched_values[i][0] == i + 1:
        print(f"indizes kaputt! {matched_values[i]} sollte index {i + 1} haben, hat aber {matched_values[i][0]}")
        sys.exit(1)
        

print(matched_values)

header_file = """#pragma once
#include <cstdint>

struct Table_Entry {
    uint8_t id;
    const char *name;
    const char *value;
};

const Table_Entry static_table[] = {\n"""

for line in matched_values:
    newline = (f"   {{{line[0]}, \"{line[1]}\", \"{line[2]}\"}},\n")
    header_file += newline

header_file += "};"
with open("../../step2/static_table.h", "w") as f:
    f.write(header_file)
    
print(header_file)