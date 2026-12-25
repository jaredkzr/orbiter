# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Layout of the station's trim sheet (st_trim, 2048 px): 16 x 16 cells of 128 px.
name -> (column, row, columns, rows). Drawn by paint.py, used by build.py."""

CELLS = {
	# plain surfaces, a fine grain only
	'white': (0, 0, 1, 1), 'lgrey': (1, 0, 1, 1), 'grey': (2, 0, 1, 1), 'dark': (3, 0, 1, 1), 'black': (4, 0, 1, 1),
	'alu': (5, 0, 1, 1), 'gold': (6, 0, 1, 1), 'copper': (7, 0, 1, 1), 'orange': (8, 0, 1, 1), 'green': (9, 0, 1, 1),
	'tan': (10, 0, 1, 1), 'glass': (11, 0, 1, 1), 'red': (12, 0, 1, 1), 'yellow': (13, 0, 1, 1), 'blue': (14, 0, 1, 1), 'steel': (15, 0, 1, 1),
	# faces of equipment boxes (about 1 m)
	'oru0': (0, 1, 2, 2), 'oru1': (2, 1, 2, 2), 'oru2': (4, 1, 2, 2), 'oru3': (6, 1, 2, 2),
	'oru4': (8, 1, 2, 2), 'oru5': (10, 1, 2, 2), 'oru6': (12, 1, 2, 2), 'oru7': (14, 1, 2, 2),
	# round things, seen from the front
	'cover': (0, 3, 4, 4), 'dock': (4, 3, 4, 4), 'cbm': (8, 3, 4, 4), 'drogue': (12, 3, 2, 2), 'grapple': (14, 3, 2, 2),
	'dish': (12, 5, 2, 2), 'sarj': (14, 5, 2, 2),
	# signs
	'target': (0, 7, 1, 1), 'label0': (1, 7, 1, 1), 'label1': (2, 7, 1, 1), 'label2': (3, 7, 1, 1),
	'us': (4, 7, 2, 1), 'jp': (6, 7, 2, 1), 'ru': (8, 7, 2, 1), 'it': (10, 7, 2, 1), 'ca': (12, 7, 2, 1),
	't_columbus': (0, 8, 4, 1), 't_japan': (4, 8, 2, 1), 't_usa': (6, 8, 2, 1), 't_leonardo': (8, 8, 4, 1), 't_unity': (12, 8, 3, 1), 'dots': (14, 7, 2, 1),
	# strips and panels
	'vent': (0, 9, 2, 1), 'fins': (2, 9, 2, 1), 'rail': (4, 9, 4, 1), 'strip': (8, 9, 4, 1), 'louvre': (12, 9, 2, 2), 'grid': (14, 9, 2, 2),
	'bay0': (0, 10, 4, 2), 'bay1': (4, 10, 4, 2), 'bay2': (8, 10, 4, 2),
	'plate': (0, 12, 4, 4), 'foil': (4, 12, 4, 4), 'dcloth': (8, 12, 4, 4), 'ribs': (12, 12, 4, 4), 'hatch': (12, 11, 2, 1), 'lens': (14, 11, 1, 1), 'lamp': (15, 11, 1, 1),
}
N, SIZE = 16, 2048

def uv (name, inset=1.5):
	"""u0, v0, u1, v1 of a cell, a little inside its edges"""
	c, r, w, h = CELLS[name]
	e = inset / SIZE
	return c / N + e, r / N + e, (c + w) / N - e, (r + h) / N - e
