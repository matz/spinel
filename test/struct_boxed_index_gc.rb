# spinel: gc-stress
# A Struct held with other values, read by a key that is converted to an
# Integer: the key and the Struct's members live through the conversion.
S = Struct.new(:a, :b)
class Two
  def to_int = ["a" * 2, "b"].map { |s| s * 2 }.size - 1
end

v = [S.new("x" * 3, [1, 2]), :z, 1.5][0]
p v[1r], v[0r], v[3/2r]
x = 1r
p v[x], v[Two.new], v[-1.0]
p v.dig(1r), v.dig(Two.new, 0)
def t
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
t { v[5r] }
t { v[0..1] }
t { v[2**70] }
t { v[[1]] }
v[1r] = "y" * 2
p v
