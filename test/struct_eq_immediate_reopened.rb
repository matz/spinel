# A Struct compared with == in a program that reopens the == of an immediate value.
$log = []
class Symbol
  def ==(o) = ($log << :sym; o.to_s == to_s)
end
class TrueClass
  def ==(o) = ($log << :tru; o == 1 || o.equal?(true))
end
S = Struct.new(:m)
def t(a, b)
  $log.clear
  r = S.new(a) == S.new(b)
  p [r, $log.tally]
end
v = [:a, "a", true, 1]
w = [:a, "a", true, 1]
4.times { |i| t(v[i], w[i]) }
t(1, 1)
p v[0] == "a", v[2] == 1
# two Struct classes made where they are compared
p Struct.new(:m).new(v[0]) == Struct.new(:m).new(v[0])
