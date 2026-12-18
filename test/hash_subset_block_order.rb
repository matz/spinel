h = {1 => 10}
p h.slice(1, &(h[1] = 20; nil))
p h.except(2, &(h[1] = 30; nil))
