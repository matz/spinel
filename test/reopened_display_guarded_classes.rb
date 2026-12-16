# A Regexp, Rational or Complex held boxed, or in an Array, writes and
# inspects through the program's reopened to_s and inspect, as CRuby's does.
class Rational
  def inspect = "QI"
  def to_s = "QS"
end
class Regexp
  def inspect = "RI"
end
class Foo; end
x = [Rational(1, 2), 1, /a/, Foo.new, Complex(1, 1)][ARGV.size]
y = [/b/, 1][ARGV.size]
z = [Complex(1, 1), 1][ARGV.size]
p x, y, z
p [x, y, z]
puts x, y, z
puts [x, y, z].join(",")
puts "#{x} #{y} #{z}"
p Rational(3, 4), /c/
puts [Rational(3, 4), /c/].inspect
f = [Foo.new, 1][ARGV.size]
puts f.to_s.start_with?("#<Foo")
puts [Complex(1, 2)], [/q/]
p [Complex(1, 2)].join, [Rational(1, 3)].join("-")
