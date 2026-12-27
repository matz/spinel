# A Struct's or Data's own == that calls super, on objects that hold themselves.
def try(l)
  puts "#{l}: #{yield.inspect}"
rescue SystemStackError, StandardError => e
  puts "#{l}: #{e.class}"
end
class S < Struct.new(:v, :o)
  def ==(x) = ($n += 1) && super
end
def ring(k, v) = k.new(v).tap { |s| s.o = s }
$n = 0
try("==") { [ring(S, 1) == ring(S, 1), $n] }
$n = 0
try("differs") { [ring(S, 1) == ring(S, 2), $n] }
try("!=") { [ring(S, 1) != ring(S, 1), ring(S, 1) != ring(S, 2)] }
try("in an Array") { [[ring(S, 1)] == [ring(S, 1)], [ring(S, 2)].include?(ring(S, 1))] }
s = S.new(1); s.o = S.new(2, s)
t = S.new(1); t.o = S.new(2, t)
u = S.new(1); u.o = S.new(3, u)
try("two") { [s == t, s == u, s == t] }
# (through an Array member)
s = S.new(1); s.o = [s]
t = S.new(1); t.o = [t]
u = S.new(1); u.o = [u, 1]
try("Array member") { [s == t, s == u] }
R = Struct.new(:v, :o) do
  def ==(x) = super(x)
end
try("block") { [ring(R, 1) == ring(R, 1), ring(R, 1) == ring(R, 2)] }
D = Data.define(:v, :l) do
  def ==(x) = super
end
def dring(v) = D.new(v, []).tap { |d| d.l << d }
try("Data") { [dring(1) == dring(1), dring(1) == dring(2)] }
try("plain") { [S.new(1, 2) == S.new(1, 2), S.new(1, 2) == S.new(1, 3), S.new(1, 2) == 5] }
# a member's == that raises leaves nothing behind
class Bad
  def ==(x) = raise(ArgumentError, "bad")
end
a = S.new(1, Bad.new)
b = S.new(1, Bad.new)
2.times { try("raises") { a == b } }
# an object is == to itself without its members being asked
try("itself") { [a == a, S.new(1, Float::NAN).then { |n| n == n }] }
