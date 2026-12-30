# `[]` on a value that holds a class below Array or Hash makes one of it:
# held in a constant, given keywords, or made by `Class.new` on a value.
def y(v) = yield(v)
class Row < Array; def z = 3; end
class Opts < Hash; end

K = y(Class) { |v| v }.new(Opts)
p K[a: 2], K[a: 2].class, K[[[1, 2]]], K.new.is_a?(Opts), K.superclass
L = y(Class) { |v| v }.new(Row)
p L[1, 2], L.new(2, 0), L[1].z, L[1].class
m = [Class][0].new(Opts)
p m[a: 1]

C = [Row, 3][ARGV.size]
p C[1, 2], C[1].z
k = [Row, Opts][ARGV.size]
p k[1, 2], k[1].class
k = [Opts, Row][ARGV.size]
p k[a: 2], k["a" => 2], k["a", 2], k[a: 2].class
def ix(k, *a) = k[*a]
p ix(Row, 1, 2), ix(Opts, 1, 2)

# an index beside them stays one
D = [{ a: 1 }, 2][ARGV.size]
p D[:a]
e = [[7, 8], 2][ARGV.size]
p e[1]
class Plain; end
F = [Plain, 3][ARGV.size]
begin
  F[1]
rescue NoMethodError => err
  puts err.message
end
