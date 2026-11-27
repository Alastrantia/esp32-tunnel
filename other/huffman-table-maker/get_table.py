# this is genuinely so insanely sadistic

import requests
import re

rfc = requests.get("https://www.rfc-editor.org/rfc/rfc7541.txt");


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
print(matched_values)