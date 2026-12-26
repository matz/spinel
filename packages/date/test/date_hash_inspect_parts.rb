# A date's hash is that of its UTC instant, and DateTime#inspect shows that
# instant's day and seconds, on a 32-bit Integer too.
require "date"
a = Date.new(2024, 2, 29)
b = DateTime.new(2024, 2, 29, 0, 0, 0)
c = DateTime.new(2024, 2, 29, 9, 0, 0, "+9")
d = DateTime.new(2024, 2, 28, 23, 0, 0, "-1")
p a.hash == b.hash, b.hash == c.hash, c.hash == d.hash
p({ a => 1 }[b], [a, b, c, d].uniq.size)
p b, c, d
p DateTime.new(2001, 2, 3, 4, 5, 6, "+7")
