"""PlatformIO script: pass OTA_PASS from src/secrets.h to the wifi uploader."""
import re
from pathlib import Path

Import("env")  # noqa: F821

text = (Path(env.subst("$PROJECT_SRC_DIR")) / "secrets.h").read_text()  # noqa: F821
match = re.search(r'^#define OTA_PASS "([^"]*)"', text, re.M)
if not match:
    raise SystemExit("OTA_PASS is missing in src/secrets.h")
# The default --debug flag would print the password.
flags = [f for f in env["UPLOADERFLAGS"] if f != "--debug"]  # noqa: F821
env.Replace(UPLOADERFLAGS=flags + ["--auth=" + match.group(1)])  # noqa: F821
