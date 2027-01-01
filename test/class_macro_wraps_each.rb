# A class macro that wraps each method it is given: in its loop, a local takes
# the method as it was, and the new one runs it
module Trace
  def trace(*names)
    names.each do |n|
      old = instance_method(n)
      define_method(n) do |*args, &blk|
        puts "-> #{self.class}##{n}"
        old.bind_call(self, *args, &blk)
      end
    end
  end
end

class Calc
  extend Trace
  def add(a, b) = a + b
  def neg(a) = -a
  trace :add, :neg
end
p Calc.new.add(1, 2), Calc.new.neg(4)

# in another class, one that yields; then wrapped again
class Text
  extend Trace
  def up(s) = s.upcase
  def each_word(s) = s.split.each { |w| yield w }
  trace :up, :each_word
  trace :up
end
p Text.new.up("a")
Text.new.each_word("x y") { |w| puts w }

# a guard, a name built from the round's, and keywords
class Memo
  def self.memoize(*names)
    names.each do |n|
      next unless method_defined?(n)
      raw = instance_method(n)
      iv = :"@memo_#{n}"
      define_method("#{n}") do |*args, **kw|
        h = instance_variable_get(iv) || instance_variable_set(iv, {})
        h.fetch([args, kw]) { h[[args, kw]] = raw.bind(self).call(*args, **kw) }
      end
    end
  end
  def sq(n) = (puts "sq"; n * n)
  def area(w:, h: 2) = (puts "area"; w * h)
  memoize :sq, :gone, :area
end
m = Memo.new
p m.sq(3), m.sq(3), m.area(w: 3), m.area(w: 3), m.area(w: 3, h: 4)

# a loop in a loop
class Nest
  def self.wrap(kinds, names)
    kinds.each do |k|
      names.each do |n|
        old = instance_method(n)
        define_method(n) { |*a| "#{k}(#{old.bind_call(self, *a)})" }
      end
    end
  end
  def add(a, b) = a + b
  def neg(a) = -a
  wrap %w[x y], [:add, :neg]
end
p Nest.new.add(1, 2), Nest.new.neg(3)

# an inherited method, and a private one
class Base
  def hi(s) = "hi #{s}"
end
class Loud < Base
  extend Trace
  def go = low(2)
  private def low(x) = x * 2
  trace :hi, :low
end
p Loud.new.hi("a"), Loud.new.go, Base.new.hi("b")
