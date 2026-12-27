# super from a Struct's or Data's own eql?: the members' eql?
def try(l)
  puts "#{l}: #{yield.inspect}"
rescue SystemStackError, StandardError => e
  puts "#{l}: #{e.class}"
end
class S < Struct.new(:v, :o)
  def eql?(x) = ($n += 1) && super
end
$n = 0
try("same") { [S.new(1, 2).eql?(S.new(1, 2)), S.new(1, 2).eql?(S.new(1, 3)), $n] }
try("Float") { [S.new(1, 2).eql?(S.new(1.0, 2)), S.new(1, 2) == S.new(1.0, 2)] }
try("other") { [S.new(1, 2).eql?(5), S.new(1, 2).eql?(nil)] }
def ring(k, v) = k.new(v).tap { |s| s.o = s }
try("ring") { [ring(S, 1).eql?(ring(S, 1)), ring(S, 1).eql?(ring(S, 2))] }
try("nested") { [S.new(1, S.new(2, "a")).eql?(S.new(1, S.new(2, "a"))), S.new(1, [1]).eql?(S.new(1, [1.0]))] }
R = Struct.new(:v, :o) do
  def eql?(x) = super(x)
end
try("block") { [R.new(1, "a").eql?(R.new(1, "a")), R.new(1, "a").eql?(R.new(1, "b"))] }
D = Data.define(:v) do
  def eql?(x) = super
end
try("Data") { [D.new(1).eql?(D.new(1)), D.new(1).eql?(D.new(1.0)), D.new(1) == D.new(1.0)] }
try("Hash key") { { S.new(1, 2) => :a }[S.new(1, 2)] }
try("uniq") { [S.new(1, 2), S.new(1, 2), S.new(2, 2)].uniq.size }
n = S.new(1, Float::NAN)
try("itself") { n.eql?(n) }
try("Rational") { S.new(Rational(1, 1), 2).eql?(S.new(1, 2)) }
# a member's == that asks eql? of the pair being compared
class Asks
  attr_accessor :pair
  def ==(x) = pair[0].eql?(pair[1])
end
class B < Struct.new(:v, :o)
  def ==(x) = super
  def eql?(x) = super
end
a = B.new(1, Asks.new)
b = B.new(1, Asks.new)
a.o.pair = [a, b]
try("eql? inside ==") { [a == b, a.eql?(b)] }
