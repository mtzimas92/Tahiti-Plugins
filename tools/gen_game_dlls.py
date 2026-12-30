# Writes src/GameDlls.h: the SHA-256 of the game's own DLLs, from Bifrost's list of original game files.
import json, pathlib
root = pathlib.Path(__file__).resolve().parents[1]
files = json.loads((root.parent / 'Bifrost-TC/server-files/game-files.json').read_text(encoding='utf-8-sig'))['Files']
dlls = sorted((f['Path'].rsplit('/', 1)[1], f['Sha256'].lower()) for f in files if f['Path'].lower().endswith('.dll'))
out = ['#pragma once', '', '// Made by tools/gen_game_dlls.py. The original DLLs of client 1.52.0.1700.', 'static const char* const kGameDlls[] = {']
out += [f'    "{sha}",  // {name}' for name, sha in dlls]
(root / 'src/GameDlls.h').write_text('\n'.join(out + ['};', '']), encoding='ascii', newline='\n')
print(len(dlls), 'DLLs')
