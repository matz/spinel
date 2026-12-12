# spinel: int64
# Kernel#Rational converts its operands in CRuby's order: a nil operand
# raises first; then each in turn a String is parsed and an object with no
# #to_r converts through its #to_int (a raise there, or an answer that is no
# Integer, leaving the object unconverted); then each object with a #to_r
# converts through it. A big Rational answer stays one.
$log = []
class Y; def to_int = ($log << :y; 3); end
class Z; def to_r = ($log << :z; Rational(1, 4)); end
class E; def to_int = ($log << :e; raise("boom")); end
class F; def to_r = raise("boomr"); end
class Bad; def to_int = ($log << :bad; 2.5); end
class BigR; def to_r = 123456789012345678901234567890r; end
def t
  r = yield.inspect
rescue => e
  r = "#{e.class}: #{e.message}"
ensure
  puts "#{r} #{$log.inspect}"
  $log.clear
end
t { Rational(Z.new, Y.new) }
t { Rational(Y.new, Z.new) }
t { Rational(Y.new, "bad") }
t { Rational("bad", Y.new) }
t { Rational(Z.new, "bad") }
t { Rational(Y.new, "2/0") }
t { Rational(Float::INFINITY, Y.new) }
t { Rational(E.new) }
t { Rational(E.new, 2) }
t { Rational(F.new) }
t { Rational(Bad.new) }
t { Rational(Bad.new, 2) }
t { Rational(2, Bad.new) }
t { Rational(Bad.new, Z.new) }
t { Rational(BigR.new) }
t { Rational(BigR.new, 7) }
t { Rational(Y.new, nil) }
y = nil
y = Y.new if ARGV.size > 5
t { Rational(y) }
t { Rational(y, 2) }
y = Y.new if ARGV.empty?
t { Rational(y) }
