# Builds <mod>/dist/<name>-<version>.zip. Build the mod first, then: python pack.py gforce-camera
import json, os, sys, zipfile

if len(sys.argv) != 2: sys.exit("usage: python pack.py <folder of the mod>")
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), sys.argv[1]))
with open("mods.json", encoding="utf-8") as f:
    mod = json.load(f)
WHERE = json.load(open("pack.json", encoding="utf-8"))  # path in the zip -> path here
os.makedirs("dist", exist_ok=True)
out = f"dist/{mod['name'].replace(' ', '-')}-{mod['version']}.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    z.write("../LICENSE", "LICENSE")
    for name in ["mods.json", "README.md"] + ["licenses/" + n for n in sorted(os.listdir("licenses"))]:
        z.write(name, name)
    for name in mod["files"]:
        z.write(WHERE[name], name)
print(out, os.path.getsize(out))
