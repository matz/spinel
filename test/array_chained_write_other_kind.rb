a = [3, 1]
$list = b = a
$list << "x"
p a, b, $list
p a.equal?(b), b.equal?($list)

c = [3.5, 1.25]
NUMBERS = d = c
NUMBERS << 9
p c, d, NUMBERS

h = { 1 => 2 }
$map = other = h
$map[3] = 1.5
$map["y"] = :z
p h, other, $map
p h.equal?($map)
