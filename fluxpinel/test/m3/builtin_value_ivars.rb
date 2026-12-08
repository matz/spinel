# The instance variables of a builtin value: an Array, a Hash, a String, a
# Random and a Proc keep them; a frozen value refuses the write.
a = [1]
a.instance_variable_set(:@t, 7)
p a.instance_variable_get(:@t), a.instance_variables
p a.instance_variable_defined?(:@t), a.instance_variable_defined?(:@u)
p a, [2].instance_variable_get(:@t)

class Array
  attr_accessor :label
  def count_up = (@n = (@n || 0) + 1)
end
b = [1]
b.label = "x"
b.count_up
p b.label, b.count_up, b.instance_variables, [2].label

class Hash
  def tag=(v)
    @tag = v
  end
  def tag = @tag
end
h = { a: 1 }
h.tag = 3
p h.tag, h, {}.tag

class String
  def mark(v) = (@mark = v)
  def marked = @mark
end
s = +"q"
s.mark(4)
p s.marked, s, (+"z").marked

# dup, clone and Hash#merge copy the variables
c = a.dup
p c.instance_variable_get(:@t), a.clone.instance_variable_get(:@t), c.equal?(a)
c.instance_variable_set(:@t, 8)
p a.instance_variable_get(:@t)
p h.dup.tag, h.clone.tag, h.merge(b: 2).tag
p s.dup.marked, s.clone.marked

# remove_instance_variable
p a.remove_instance_variable(:@t), a.instance_variables
begin
  a.remove_instance_variable(:@nope)
rescue NameError => e
  p e.message
end

# a Random and a Proc
r = Random.new(1)
r.instance_variable_set(:@x, 2)
p r.instance_variable_get(:@x)
pr = proc { }
pr.instance_variable_set(:@x, 3)
p pr.instance_variable_get(:@x)

# a frozen value
[5, :sym, nil, [1].freeze, "lit"].each do |v|
  begin
    v.instance_variable_set(:@t, 1)
  rescue FrozenError => e
    p e.message
  end
end
p 5.instance_variable_get(:@a), 5.instance_variables, 5.instance_variable_defined?(:@a)

# a name that is no instance variable's
o = Object.new
begin
  o.instance_variable_get(:a)
rescue NameError => e
  p e.message
end
begin
  o.instance_variable_set("x", 1)
rescue NameError => e
  p e.message
end

# the variables stay over collections, and a value that is gone leaves none
keep = Array.new(50) { |i| x = [i]; x.label = "l#{i}"; x }
2000.times { |i| t = [i]; t.label = i.to_s }
GC.start
p keep.map(&:label).uniq.size, keep[49].label

# a subclass of Numeric
class Money < Numeric
  def initialize(c) = @c = c
  attr_reader :c
  def <=>(o) = c <=> o.c
end
m = Money.new(5)
p m.c, m.is_a?(Numeric), m.is_a?(Comparable), m > Money.new(3), Money.ancestors.include?(Numeric)

# allocate of an exception class
class Err < StandardError
  def initialize(a)
    super("m#{a}")
    @z = 1
  end
end
e = Err.allocate
p e.class, e.message, e.instance_variables
p StandardError.allocate.message
