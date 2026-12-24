a = [10, 20, 30, 40]
h = {x: 1, y: 1..2}
i = h[:y]
p a[i]
def get(h, k) = h[k]
p a[get(h, :y)]
