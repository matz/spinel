# Kernel#Rational, #Complex, #Integer and #Float of a builtin subclass's object call
# the conversion method the program gives it, typed and boxed
class B < Array; def to_r = 3; end
class H < Hash; def to_r = 2.5r; end
class S < String; def to_r = 9r; end
class Iy < Array; def to_i = 6; end
module Cv; def to_c = Complex(3, 4); end
class Cm < Array; include Cv; end
class Fs < Array; def to_f = "x"; end
def t
  yield
rescue => e
  p [e.class, e.message]
end
t { p Rational(B.new) }
t { p Rational(H.new) }
t { p Rational(H.new, 2) }
t { p Rational(4, H.new) }
t { p Rational(S.new("1/3")) }
t { p Rational(B.new, exception: false) }
t { p Rational(H.new, exception: false) }
t { p Rational([1], exception: false) }
t { p Integer(Iy.new) }
t { p Complex(Cm.new) }
t { p Complex(Cm.new, 1) }
t { p Float(Fs.new) }
xs = [H.new, 5, nil, "2/3", 1.5, [1]][ARGV.size]
t { p Rational(xs) }
ys = [5, H.new][ARGV.size]
t { p Rational(ys) }
zs = [nil, H.new][ARGV.size]
t { p Rational(zs) }
t { p Rational([1]) }
t { p Integer(B.new) }
class Own < Array
  def to_r = Rational(3, 4)
end
os = [Own.new, [1, 2], 5][ARGV.size]
p((Rational(os) rescue $!.class))
class C2 < Array
  def to_c = Complex(1, 2)
end
p Complex(C2.new)
cs = [C2.new, 5][ARGV.size]
p Complex(cs)
class I2 < Array
  def to_int = 4
  def to_i = 6
end
p Integer(I2.new)
is = [I2.new, 5][ARGV.size]
p Integer(is)
class F2 < Array
  def to_f = 1.5
end
p Float(F2.new)
fs = [F2.new, 5][ARGV.size]
p Float(fs)
bx = [[1], 5][ARGV.size]
p((Rational(bx) rescue $!))
p Rational(bx, exception: false)
y = [[1], 5][ARGV.size]
p((Complex(y) rescue $!), (Integer(y) rescue $!), (Float(y) rescue $!))
