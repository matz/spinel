x = 1; h = {}; h.store(x, (x = 5)); p h
x = 1; h = {}; h[x] = (x = 5); p h
x = 1; h = {}; h.update(x => (x = 5)); p h
