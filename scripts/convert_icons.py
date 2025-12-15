from pathlib import Path
from PIL import Image

base = Path('logo.png')
img = Image.open(base).convert('RGBA')
assets = Path('assets')
win_dir = assets / 'windows'
mac_dir = assets / 'macos'
linux_dir = assets / 'linux'
for d in (win_dir, mac_dir, linux_dir):
    d.mkdir(parents=True, exist_ok=True)

icon_sizes = [(16,16), (32,32), (48,48), (64,64), (128,128), (256,256)]
img.save(win_dir / 'break-out.ico', sizes=icon_sizes)
img.save(linux_dir / 'break-out.png')
img.save(mac_dir / 'break-out.icns', sizes=icon_sizes)
print('created icons')
