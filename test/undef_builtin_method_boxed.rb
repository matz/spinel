# An undef of a builtin's method holds for a value whose class only the run
# time knows, as it does for one of a known class.
def try
  yield
rescue NoMethodError => e
  [e.message, e.name, e.args]
end

class Foo
  def upcase = :foo
end
class Kid < String
end
class Own < String
  def upcase = :own
end

def up(x) = x.upcase

p up(+"q"), up(:a)
early = [+"q", 1][0]
p early.upcase, early.respond_to?(:upcase)

class String
  undef upcase
  undef_method :center
  def swapcase = 6
  undef swapcase
  undef <<
end

mixed = [+"q", :a, 3, Foo.new, Kid.new("k"), Own.new("o")]
mixed.each { |v| p try { v.upcase } }
p mixed.map { |v| v.respond_to?(:upcase) }
p mixed.map { |v| v.respond_to?(:downcase) }
p try { up(+"q") }, up(:a)
p [+"q", :a].map { |v| try { v.swapcase } }
p [+"q", [1]].map { |v| try { v << 2 } }
s = [+"q", nil][0]
k = [3]
p try { s.center((p :arg; 5), "*") }
p try { s.center(*k, "*") }
p try { s&.upcase }, [nil, +"q"][0]&.upcase
p try { s.send(:upcase) }
p s.downcase, s.respond_to?(:center), s.respond_to?(:size)

class Array
  undef first
  undef []
end
class Hash
  undef fetch
end
class Integer
  undef succ
end
class Float
  undef floor
end
class NilClass
  undef to_a
end
class Range
  undef sum
end
rows = [[7, 8], { 0 => 5 }, 3, 2.5, nil, 1..3]
p rows.map { |v| v.respond_to?(:first) }
rows.each do |v|
  p try { v.first }
  p((v.fetch(0) { 1 } rescue $!.message))
  p try { v.succ }
  p try { v.floor }
  p try { v.to_a }
  p try { v.sum { 1 } }
end
p try { rows.first }
h = rows.last(5).first(1) rescue p($!.name)
p try { [[1], { 0 => 5 }].each { |v| p v[0] } }
