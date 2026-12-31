# A visibility word a class method makes over an inherited method holds once it
# has run, inside an iterator's block too: the block keeps self.
class Base
  private def a = 1
  private def b = 2
  private def c = 3
  private def d = 4
  private def e = 5
  def f = 6
  def g = 7
end

class Under < Base
  def self.each_a = [1].each { public :a }
  def self.times_b = 2.times { public :b }
  def self.nest_c = { x: 1 }.each { |_k, _v| [2].map { public :c } }
  def self.tap_d = Object.new.tap { send(:public, :d) }
  def self.pick_e(items, want) = items.each { |i| public :e if i == want }
  def self.hide_f = [1].each { private :f }
  def self.guard_g = 1.upto(1) { protected :g }
end

def see_a(o)
  p o.respond_to?(:a)
  p o.a
rescue NoMethodError => err
  p err.class
end
def see_b(o)
  p o.respond_to?(:b)
  p o.b
rescue NoMethodError => err
  p err.class
end
def see_c(o)
  p o.respond_to?(:c)
  p o.c
rescue NoMethodError => err
  p err.class
end
def see_d(o)
  p o.respond_to?(:d)
  p o.d
rescue NoMethodError => err
  p err.class
end
def see_e(o)
  p o.respond_to?(:e)
  p o.e
rescue NoMethodError => err
  p err.class
end
def see_f(o)
  p o.respond_to?(:f)
  p o.f
rescue NoMethodError => err
  p err.class
end
def see_g(o)
  p o.respond_to?(:g)
  p o.g
rescue NoMethodError => err
  p err.class
end

o = Under.new
see_a(o); Under.each_a; see_a(o)
see_b(o); Under.times_b; see_b(o)
see_c(o); Under.nest_c; see_c(o)
see_d(o); Under.tap_d; see_d(o)

# A block that runs no times, or whose condition never holds, writes nothing.
Under.pick_e([], 1); see_e(o)
Under.pick_e([1, 2], 3); see_e(o)
Under.pick_e([1, 2], 2); see_e(o)

see_f(o); Under.hide_f; see_f(o)
see_g(o); Under.guard_g; see_g(o)

# The superclass keeps its own visibility.
p Base.new.respond_to?(:a)
p Base.new.f
