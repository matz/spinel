# a reopened Object's #to_r answers for every value but a number, a String
# and nil; a module's #to_int for a Hash subclass; a private #to_f too
class Object
  def to_r = Rational(1, 9)
end
module Rr
  def to_int = 7
end
class Hh < Hash
  include Rr
end
class Pf < Array
  private def to_f = 4.5
end
def t
  yield
rescue => e
  p [e.class, e.message]
end
t { p Rational(:a) }
t { p Rational(5) }
t { p Rational(nil) }
t { p Rational(true) }
t { p Rational(Hh.new) }
t { p Integer(Hh.new) }
t { p Integer(Hh.new, 2) }
xs = [Hh.new, 3, 2.5, nil, "7"][ARGV.size]
t { p Integer(xs) }
t { p Float(xs) }
t { p Float(Pf.new) }
t { p Rational("1/3") }
