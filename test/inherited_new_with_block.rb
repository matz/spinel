# `new` with a block in a class method that runs for a subclass, reached by
# super_method: it builds the subclass, whatever its initialize does with the
# block.
class Base
  attr_reader :v
  def self.pass(a, &b) = new(a, &b)
  def self.lit(a)
    n = 0
    r = new(a) { |q| n += 1; w = [q, a].map { |z| z + n }; w }
    [r, n]
  end
  def self.pop(a, &b) = new(a.pop, &b)
  def initialize(x, &b) = @v = [x, b ? b.call(10) : nil]
end
class Same < Base
  def self.pass(a, &b) = :same
  def self.lit(a) = :same
  def self.pop(a, &b) = :same
end
class Yielding < Base
  def self.pass(a, &b) = :yielding
  def self.lit(a) = :yielding
  def self.pop(a, &b) = :yielding
  def initialize(x) = @v = [:y, yield(x)]
end
def show(o) = puts("#{o.class} #{o.v.inspect}")

show Same.method(:pass).super_method.call(1)
show Same.method(:pass).super_method.call(1) { |q| q + 5 }
show Yielding.method(:pass).super_method.call(1) { |q| q + 7 }
show Same.method(:pop).super_method.call([1, 2]) { |q| q * 3 }
show Yielding.method(:pop).super_method.call([1, 2]) { |q| q * 3 }
[Same.method(:lit), Yielding.method(:lit)].each do |m|
  o, n = m.super_method.call(1)
  show o
  p n
end
show Base.pass(3) { |q| q }
show Base.lit(2).first

# a parent whose initialize yields
class Always
  attr_reader :v
  def self.two(a) = [new(a) { a + 7 }, new(a) { a + 8 }]
  def initialize(x) = @v = [x, yield]
end
class Child < Always
  def self.two(a) = :child
end
class Other < Always
  def self.two(a) = :other
  def initialize(x) = @v = [:other, x]
end
Child.method(:two).super_method.call(1).each { |o| show o }
Other.method(:two).super_method.call(1).each { |o| show o }
Always.two(2).each { |o| show o }
