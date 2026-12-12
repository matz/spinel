# spinel: int64
# Kernel#Rational sent by name answers what the bare call answers, a big
# Rational included; an object's #to_int with optional parameters converts
# it, called with their defaults
class BigR; def to_r = 123456789012345678901234567890r; end
class Z; def to_r = Rational(1, 4); end
class O; end
class Y; def to_int(x = 3) = x; end
class W; def to_int(x = 2.5) = x; end
def t
  yield.inspect
rescue => e
  "#{e.class}: #{e.message}"
end
puts t { nil.send(:Rational, BigR.new) }
puts t { send(:Rational, BigR.new, 7) }
puts t { Kernel.Rational(BigR.new) }
puts t { nil.send(:Rational, Z.new) }
puts t { nil.send(:Rational, 10**30, 7) }
puts t { O.new.send(:Rational, BigR.new) }
puts t { O.new.send(:Rational, 10**30, 7) }
x = O.new.send(:Rational, 1, 3)
p x + 1
puts t { Rational(Y.new) }
puts t { Rational(Y.new, 2) }
puts t { Rational(2, Y.new) }
puts t { Rational(W.new) }
puts t { Rational(W.new, 2) }

# one that raises leaves the object unconverted, as a raising #to_int with
# no parameters does
class OptRaises
  def to_int(x = 3) = raise("boom #{x}")
end
puts t { Rational(OptRaises.new) }
puts t { Rational(OptRaises.new, 2) }
puts t { Rational(2, OptRaises.new) }

# one that yields is spliced where it is called and has no function of its
# own: it converts as the bridge does a #to_int without parameters
class OptYields
  def to_int(x = 3) = yield
end
puts t { Rational(OptYields.new) }
