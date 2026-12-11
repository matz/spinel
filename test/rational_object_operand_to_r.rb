# Kernel#Rational with an object operand converts it through its to_r, or
# its to_int where it has no to_r, and divides the two; a to_r that answers
# no Rational is TypeError naming what it gave
class Y; def to_int = 3; end
class Z; def to_r = Rational(1, 4); end
class YZ; def to_int = 3; def to_r = Rational(1, 4); end
class ZB; def to_r = 5; end
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
puts t { Rational(Y.new) }
puts t { Rational(Y.new, 2) }
puts t { Rational(2, Y.new) }
puts t { Rational(Z.new) }
puts t { Rational(Z.new, 2) }
puts t { Rational(2, Z.new) }
puts t { Rational(Z.new, Y.new) }
puts t { Rational(YZ.new, 3) }
puts t { Rational(1.5, Y.new) }
puts t { Rational(1.5, Z.new) }
puts t { Rational("1/3", Z.new) }
puts t { Rational(ZB.new) }
puts t { Rational(2, ZB.new) }
puts t { Rational(Y.new, 0) }
log = []
puts t { Rational((log << :a; Z.new), (log << :b; 3)) }
p log
r = Rational(Z.new, 2)
p r + 1
# a conversion whose answer is boxed is judged at run time
class P; def initialize(x) = @x = x; def to_r = @x; end
class Q; def initialize(x) = @x = x; def to_int = @x; end
puts t { Rational(P.new(Rational(2, 3)), 2) }
puts t { Rational(P.new(5), 2) }
puts t { Rational(P.new("x")) }
puts t { Rational(Q.new(4), 3) }
["x", 2.5, nil].each do |v|
  puts "#{t { Rational(Q.new(v)) }} | #{t { Rational(Q.new(v), 3) }} | #{t { Rational(3, Q.new(v)) }}"
end
