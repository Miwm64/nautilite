"""Render CTest's JUnit report as a GitHub Actions job summary."""

from html import escape
import sys
from pathlib import Path
from xml.etree import ElementTree

if not Path(sys.argv[1]).is_file():
    print("Component test report unavailable. Check the build and test logs.")
    sys.exit(0)

suite = ElementTree.parse(sys.argv[1]).getroot()
cases = suite.findall("testcase")
failures = []
skipped = 0
rows = []
total_ms = 0
for case in cases:
    name = escape(case.attrib["name"]).replace("|", "&#124;")
    ms = float(case.get("time", "0")) * 1000
    total_ms += ms
    if case.find("failure") is not None or case.find("error") is not None:
        status = "❌ Failed"
        output = case.findtext("system-out") or case.findtext("failure") or "See job log."
        failures.append((name, output))
    elif case.find("skipped") is not None or case.get("status") == "notrun":
        status = "⏭️ Skipped"
        skipped += 1
    else:
        status = "✅ Passed"
    rows.append(f"| {name} | {status} | {ms:.2f} ms |")

passed = len(cases) - len(failures) - skipped
print("## Component tests\n")
print(f"**{passed}/{len(cases)} passed** · {len(failures)} failed · "
      f"{skipped} skipped · {total_ms:.2f} ms combined\n")
print("| Test | Result | Duration |")
print("| :--- | :--- | ---: |")
print(*rows, sep="\n")
for name, output in failures:
    print(f"\n<details><summary>❌ {name}</summary>\n")
    print(f"<pre>{escape(output[:8000])}</pre>\n\n</details>")
