# A super in a Struct's own each or each_pair takes a block, or a Proc with `&`.
class Doubled < Struct.new(:a, :b)
  def each
    super { |x| yield x * 2 }
    :own
  end
end
p Doubled.new(1, 2).each { |x| p x }

Passed = Struct.new(:a, :b) do
  def each = super { |x| yield x }
  def each_pair = super() { |k, v| yield k, v }
end
s = Passed.new(1, "x")
p s.each { |x| p x }.equal?(s)
s.each_pair { |k, v| p [k, v] }

Handed = Struct.new(:a, :b) do
  def each(&b) = super(&b)
  def each_pair(&b)
    puts "pairs"
    super(&b)
  end
end
h = Handed.new(3, nil)
h.each { |x| p x }
p h.each_pair { |pair| p pair }.equal?(h)
p h.each.size

# each member is read as the walk reaches it
Live = Struct.new(:a, :b) do
  def each
    super do |x|
      self.b = 20 if x == 1
      yield x
    end
  end
end
Live.new(1, 2).each { |x| p x }

# leaving the block early
First = Struct.new(:a, :b, :c) do
  def each
    super { |x| return x if x > 1 }
    nil
  end
  def each_pair
    r = super { |k, v| break k if v == 3 }
    yield r
  end
end
p First.new(1, 2, 3).each
First.new(1, 2, 3).each_pair { |k| p k }

# more than one of them, and one in a block
Twice = Struct.new(:a, :b) do
  def each
    super { |x| yield x }
    [10].each { |n| super() { |x| yield x + n } }
    super { |x| super() { |y| yield [x, y] } }
  end
end
Twice.new(1, 2).each { |x| p x }

# the hidden method does not show
p Doubled.instance_methods(false), Doubled.new(1, 2).respond_to?(:each)

# below a class with members of its own kind
class Base < Struct.new(:a); end
class Sub < Base
  def each = super { |x| yield [x] }
end
Sub.new(4).each { |x| p x }
boxed = [Doubled.new(5, 6), [7]]
boxed.each { |o| o.each { |x| p x } }

# without a block, the method's own rules hold
begin
  Passed.new(1, 2).each
rescue LocalJumpError => e
  puts e.message
end
p Handed.new(1, 2).each.to_a
class Object3 < Struct.new(:a, :b)
  def each
    n = 0
    r = super { |x| n += x }
    [n, r.equal?(self)]
  end
end
p Object3.new(3, 4).each

# in a method that takes parameters, a bare one passes them on
def refused
  p yield
rescue ArgumentError => e
  puts e.message
end
Rest = Struct.new(:a, :b) do
  def each(*args) = super { |x| yield x }
  def each_pair(first = 1) = super() { |k, v| yield k, v }
end
Rest.new(1, 2).each { |x| p x }
Rest.new(1, 2).each_pair { |k, v| p [k, v] }
refused { Rest.new(1, 2).each(5) { |x| p x } }
Takes = Struct.new(:a) do
  def each(n, k: 1) = super { |x| yield x }
  def each_pair = super(1) { |x| yield x }
end
refused { Takes.new(1).each(2) { |x| p x } }
refused { Takes.new(1).each_pair { |x| p x } }
