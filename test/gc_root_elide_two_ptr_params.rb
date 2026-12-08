# A method that reads two Array parameters and cannot collect builds no GC
# frame for either (`lml`). The second one's root once stood in the first's
# region and kept it. A block parameter's root comes first in the text though
# its local is last, and goes with them (`lmlb`). One that allocates after its
# reads keeps both roots (`mix`): the C call takes the parameters before the
# allocating argument runs. A parameter whose name is too long for the pass
# keeps its root (`long_len`).
#: (Array[Float] ls, Array[Float] md, Integer c, Float s) -> Float
def lml(ls, md, c, s) = -0.5 * ls[c] + (s * s) / md[c]

#: (Array[Float] ls, Array[Float] md, Integer c) { (Float) -> Float } -> Float
def lmlb(ls, md, c, &blk) = -0.5 * ls[c] + 1.0 / md[c]

#: (Array[Integer] a, Array[Integer] b, Integer n) -> Integer
def mix(a, b, n) = a[n] + b[n.to_s.size]

#: (Array[Integer]) -> Integer
def long_len(aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa)
  aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.length
end

ls = Array.new(8) { |k| k * 0.25 }
md = Array.new(8) { |k| 1.0 + k }
v = 0.0
i = 0
while i < 7
  v += lml(ls, md, i, i * 0.5) + lml(ls, md, 7 - i, 1.5)
  v += lmlb(ls, md, i) { |x| x }
  i += 1
end
p v
p mix([1, 2, 3], [10, 20, 30, 40], 2)
GC.start
p mix(Array.new(3) { |k| k * 2 }, Array.new(5) { |k| k * 100 }, 2)
p long_len([1, 2, 3])
