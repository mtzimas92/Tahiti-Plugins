"""Builds the player zip. Unzipped into the Marvel Heroes folder, every file lands where the game reads it.
The inputs that are not in this repository (the official Jarvis release, patch.sip, two more screen files) are read from the folder above it.
It stops when a file differs from the one installed in the game folder, which is the one that was tested.
usage: python -I release/make.py   -> out/Tahiti-Client-Files-<date>.zip"""
import datetime, hashlib, os, zipfile
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.basename(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
J = 'sipbuild/out/jarvis/official-1.1.0/x/'; W = 'UnrealEngine3/Binaries/Win64/'; H = 'Data/GFx/MarvelHUD/'; D = 'Tahiti-Client-Files/'
FILES = {'Data/Game/patch.sip': 'sipbuild/out/balance/patch.sip', W + 'dinput8.dll': J + 'v52/dinput8.dll', W + 'Plugins/TbuePlugin.dll': HERE + '/out/TbuePlugin.dll',
         H + 'hud_manager': 'tooltipfix-x/GFx/MarvelHUD/hud_manager'}
GAME = 'D:/Marvel Heroes/'
for n in ('mapWaypointPanel', 'characterSheet', 'craftingPanel', 'stashPanel', 'vendorPanel', 'rosterPanel', 'partyHudPanel'): FILES[H + n + '.gfx'] = GAME + H + n + '.gfx'   # the tested ones
LICENSES = {D + 'LICENSE-Jarvis.txt': J + 'LICENSE.txt', D + 'LICENSE-ImGui.txt': J + 'ThirdPartyLicenses/ImGui.txt', D + 'LICENSE-MinHook.txt': J + 'ThirdPartyLicenses/MinHook.txt'}
JARVIS_ZIP = 'c97e892fc97e2affd2d026030e7d0f031a997d4cc39a32f900ec525303ef8ed1'   # as published on GitHub
read = lambda p: open(os.path.join(root, p), 'rb').read()
if hashlib.sha256(read('sipbuild/out/jarvis/official-1.1.0/Jarvis-1.1.0.zip')).hexdigest() != JARVIS_ZIP: raise SystemExit('not the official Jarvis 1.1.0 zip')
with zipfile.ZipFile(os.path.join(root, 'sipbuild/out/jarvis/official-1.1.0/Jarvis-1.1.0.zip')) as z:
    if z.read('v52/dinput8.dll') != read(J + 'v52/dinput8.dll'): raise SystemExit('dinput8.dll is not the one from the official zip')
data = {k: read(v) for k, v in FILES.items()}
for k in data:
    if hashlib.sha256(open(GAME + k, 'rb').read()).digest() != hashlib.sha256(data[k]).digest(): raise SystemExit('not the file that is installed and tested: ' + k)
readme = '''Tahiti client files (Jarvis 1.1.0 + Tbue plugin + patch.sip)

1. Close the game.
2. Unzip this file into your Marvel Heroes folder (the one that contains "Data" and "UnrealEngine3").
3. Say yes when Windows asks to replace files.

Start the game with the Bifrost launcher. It replaces patch.sip when the server has a newer one.
Do not put other .dll files in the Plugins folder; the launcher moves unknown ones aside.

F6 in game opens the command list. Loot filter: /lootfilter. DPS meter: click "DPS METER" at the top left.
Your settings are saved in UnrealEngine3\\Binaries\\Win64\\Plugins\\Tahiti.

dinput8.dll is the official Jarvis 1.1.0 release for client 1.52, unchanged: https://github.com/Crypto137/Jarvis

SHA-256 (first 16 characters):
''' + ''.join(f'  {hashlib.sha256(b).hexdigest()[:16]}  {k}\n' for k, b in data.items())
out = os.path.join(root, HERE, 'out', f'Tahiti-Client-Files-{datetime.date.today():%Y%m%d}.zip')
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for k, b in data.items(): z.writestr(k, b)
    for k, v in LICENSES.items(): z.writestr(k, read(v))
    z.writestr(D + 'README.txt', readme.replace('\n', '\r\n'))
print(out, os.path.getsize(out))
