import os
import sys

Import("env")

esptool = os.path.join(
    os.path.dirname(sys.executable), "esptool.exe" if os.name == "nt" else "esptool"
)
env.Replace(OBJCOPY=esptool, UPLOADER=esptool)
