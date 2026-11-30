# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Run inside Blender by partkit.py: builds one part type.
    blender -b --python blender_build.py -- <type> <out root> <work dir> [--blend DIR] [--only MESH] [--parts DIR] [--lod1]
"""
import importlib, os, sys
HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, HERE); sys.path.insert (0, os.path.join (HERE, 'parts'))
import partlib as pl
import kitdefs as kd

argv = sys.argv[sys.argv.index ('--') + 1:]
ptype, out_root, work = argv[0], argv[1], argv[2]
blend = argv[argv.index ('--blend') + 1] if '--blend' in argv else None
only = argv[argv.index ('--only') + 1] if '--only' in argv else None
if '--parts' in argv: sys.path.insert (0, argv[argv.index ('--parts') + 1])   # (a builder outside parts/)
mod = importlib.import_module (ptype)
res = pl.run (mod, out_root, work, blend, only, lod1='--lod1' in argv)
if not only:
	pdir = os.path.join (out_root, 'Parts', kd.KIT)
	os.makedirs (pdir, exist_ok=True)
	with open (os.path.join (pdir, ptype + '.part'), 'w', newline='\n') as f:
		f.write (pl.dumps (res) + '\n')
print ('PARTKIT done %s' % ptype)
