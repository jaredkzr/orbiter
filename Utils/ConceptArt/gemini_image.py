# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Images from Google's Gemini image models (generateContent), for concept art (Utils/ConceptArt):
  python3 Utils/ConceptArt/gemini_image.py <out.png> "<prompt>" [--image in.png ...] [--model M] [--aspect 1:1]
The API key is read from $GEMINI_KEY_FILE (default ~/.config/gemini_key), never from the
command line. Writes the first image of the reply; prints a JSON line (model, seconds,
text the model sent back). Input images (e.g. renders to restyle) go before the prompt."""

import base64, json, os, sys, time, urllib.request, urllib.error

MODEL = "gemini-3-pro-image"
URL = "https://generativelanguage.googleapis.com/v1beta/models/%s:generateContent"


def key ():
	return open (os.path.expanduser (os.environ.get ("GEMINI_KEY_FILE", "~/.config/gemini_key"))).read ().strip ()


def generate (prompt, images=(), model=MODEL, aspect="1:1", retries=3, timeout=300):
	"""(png bytes, the reply's text parts)"""
	parts = [{"inline_data": {"mime_type": "image/png", "data": base64.b64encode (open (p, "rb").read ()).decode ()}} for p in images]
	parts.append ({"text": prompt})
	body = {"contents": [{"parts": parts}],
	        "generationConfig": {"responseModalities": ["IMAGE", "TEXT"], "imageConfig": {"aspectRatio": aspect}}}
	req = urllib.request.Request (URL % model, json.dumps (body).encode (), {"Content-Type": "application/json", "x-goog-api-key": key ()})
	for attempt in range (retries):
		try:
			d = json.load (urllib.request.urlopen (req, timeout=timeout))
			break
		except urllib.error.HTTPError as e:
			msg = e.read ().decode (errors="replace")[:300]
			if e.code in (429, 500, 503) and attempt + 1 < retries:
				time.sleep (20 * (attempt + 1))
				continue
			raise RuntimeError ("Gemini %d: %s" % (e.code, msg))
	png, text = None, []
	for c in d.get ("candidates", []):
		for p in c.get ("content", {}).get ("parts", []):
			if "inlineData" in p and png is None: png = base64.b64decode (p["inlineData"]["data"])
			elif "text" in p: text.append (p["text"])
	if png is None: raise RuntimeError ("no image in reply: %s" % (" ".join (text) or json.dumps (d)[:300]))
	return png, text


def main ():
	a = sys.argv[1:]
	opt = lambda k, d=None: a[a.index (k) + 1] if k in a else d
	imgs = [a[i + 1] for i, x in enumerate (a) if x == "--image"]
	t0 = time.time ()
	png, text = generate (a[1], imgs, opt ("--model", MODEL), opt ("--aspect", "1:1"))
	os.makedirs (os.path.dirname (os.path.abspath (a[0])), exist_ok=True)
	open (a[0], "wb").write (png)
	print (json.dumps ({"out": a[0], "model": opt ("--model", MODEL), "s": round (time.time () - t0, 1), "text": " ".join (text)[:200]}))


if __name__ == "__main__":
	main ()
