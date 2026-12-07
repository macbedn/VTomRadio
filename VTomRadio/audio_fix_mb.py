# (MB) Audio buffer fix for Arduino core 3.3.7 (ESP32-S3).
# Before every build checks whether liblwip.a and libesp_netif.a in the framework are
# the fixed versions (Lib_tools from VaraiTamas/yoRadio, larger TCP buffers).
# If they are the originals: backs them up and puts in the fix from the ZIP archive.
# If they are something else (e.g. a newer core): touches nothing, only warns.
# The fix archive lives outside the repository: ../../lib-fix-core-3.3.7/

import hashlib
import os
import shutil
import zipfile

Import("env")  # noqa: F821 (provided by PlatformIO)

FILES = {
    # name: (MD5 of the core 3.3.7 original, MD5 with the fix)
    "liblwip.a": ("c8add421d7a4a08ed7a066d648d39f7a", "16e4a2d94615a86b506f2b7999adb693"),
    "libesp_netif.a": ("493c72ab977fd3fb7d75658205223e7f", "a4c11c7f5c9f3ed6ec9e7a123c2876e0"),
}

ZIP_PATH = os.path.normpath(os.path.join(
    env.subst("$PROJECT_DIR"), "..", "..",  # noqa: F821
    "lib-fix-core-3.3.7", "esp32s3_IDF_5_5_2_core_3_3_7.zip"))


def md5_bytes(data):
    return hashlib.md5(data).hexdigest()


def md5_file(path):
    with open(path, "rb") as f:
        return md5_bytes(f.read())


def warn(text):
    print("")
    print("!" * 70)
    print("audio_fix: " + text)
    print("!" * 70)
    print("")


def main():
    pkg = env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs")  # noqa: F821
    if not pkg:
        warn("nie znaleziono framework-arduinoespressif32-libs, poprawka niesprawdzona")
        return
    lib_dir = os.path.join(pkg, "esp32s3", "lib")

    state = {}
    for name, (orig, fixed) in FILES.items():
        path = os.path.join(lib_dir, name)
        md5 = md5_file(path) if os.path.isfile(path) else None
        state[name] = "fix" if md5 == fixed else ("orig" if md5 == orig else "inne")

    if all(s == "fix" for s in state.values()):
        print("audio_fix: poprawka bufora audio na miejscu")
        return

    if any(s == "inne" for s in state.values()):
        warn("liblwip.a / libesp_netif.a nie pasuja ani do oryginalu, ani do poprawki "
             "(inny core niz 3.3.7?). Niczego nie zmieniam. Stan: %s" % state)
        return

    if not os.path.isfile(ZIP_PATH):
        warn("brak archiwum z poprawka: %s. Radio skompiluje sie BEZ poprawki." % ZIP_PATH)
        return

    with zipfile.ZipFile(ZIP_PATH) as z:
        data = {name: z.read(name) for name in FILES}
    for name, (_, fixed) in FILES.items():
        if md5_bytes(data[name]) != fixed:
            warn("plik %s w archiwum ma zla sume MD5, niczego nie zmieniam" % name)
            return

    backup_dir = os.path.join(pkg, "esp32s3", "lib-oryginal-przed-audio-fix")
    os.makedirs(backup_dir, exist_ok=True)
    for name in FILES:
        path = os.path.join(lib_dir, name)
        if state[name] == "orig" and not os.path.isfile(os.path.join(backup_dir, name)):
            shutil.copy2(path, os.path.join(backup_dir, name))
        if state[name] != "fix":
            with open(path, "wb") as f:
                f.write(data[name])
    print("audio_fix: poprawka bufora audio WSTAWIONA (kopia oryginalow: %s)" % backup_dir)


main()
