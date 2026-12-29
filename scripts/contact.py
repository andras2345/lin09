"""contact.py OUT.jpg COLS WIDTH FILES... - put screenshots side by side for a quick look."""
import sys
from PIL import Image
out, cols, w = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
ims = []
for f in sys.argv[4:]:
    im = Image.open(f).convert("RGB"); ims.append(im.resize((w, round(w * im.height / im.width)), Image.LANCZOS))
h = max(i.height for i in ims); rows = -(-len(ims) // cols)
s = Image.new("RGB", (cols * (w + 6), rows * (h + 6)), (90, 90, 90))
for n, im in enumerate(ims): s.paste(im, (n % cols * (w + 6), n // cols * (h + 6)))
s.save(out, quality=88)
