# spinel: int64
# Integer#round(-n, half:) near the ends of the machine word answers the
# Bignum the keyword-less round does, never a wrapped value.
max = 9223372036854775807
min = -9223372036854775808
[:up, :down, :even, nil].each do |m|
  p max.round(-1, half: m)
  p min.round(-1, half: m)
  p max.round(-19, half: m)
  p min.round(-19, half: m)
  p max.round(-20, half: m)
end
p 9223372036854775805.round(-1, half: :even)
p 9223372036854775805.round(-1, half: :down)
p 9223372036854775805.round(-1, half: :up)
p(-9223372036854775805.round(-1, half: :even))
p(-9223372036854775805.round(-1, half: :down))
p 5000000000000000000.round(-19, half: :even)
p 5000000000000000000.round(-19, half: :down)
p 5000000000000000000.round(-19, half: :up)
p(-5000000000000000000.round(-19, half: :up))
p 25.round(-1, half: :even)
p 35.round(-1, half: :even)
p(-25.round(-1, half: :even))
p 25.round(-1, half: :down)
p 25.round(-1, half: :up)
p max.round(-1)
n = -1
p max.round(n, half: :even)
x = [max, 1.5].first
p x.round(-1, half: :even)
p max.floor(-1), max.ceil(-1), min.floor(-1), min.ceil(-1), max.truncate(-1)
