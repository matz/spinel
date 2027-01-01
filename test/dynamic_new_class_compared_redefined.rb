# As dynamic_new_class_compared, beside a class that defines its `==` again
# after a call of the first: each is an instance method of a plain class.
class Maker
  def initialize(k) = @k = k
  def make(v) = @k.new(v)
end
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base
  def advance(x) = (x * 31 + @n) & 1048575
end
class Learner < Base
  def advance(x) = (x * 17 + @n) & 1048575
end
class Holder
  def initialize(model) = @model = model
  attr_reader :model
end
Maker.new(Fiber[:plugin]).make("s") if ARGV.size > 5
class Pt
  def initialize(a) = @a = a
  attr_reader :a
  def ==(o) = o.class == self.class && o.a == a
end
def mixed?(h)
  first = nil
  mixed = false
  h.each_key do |k|
    t = k.is_a?(String) ? String : k.is_a?(Symbol) ? Symbol : k.class
    if first.nil?
      first = t
    elsif t != first
      mixed = true
      break
    end
  end
  mixed
end
p Pt.new(1) == Pt.new(1)
class Pt
  def ==(o) = o.is_a?(Pt) && o.a == a + 0
end
p mixed?({1 => 2, "a" => 3}), mixed?({a: 1, b: 2}), Pt.new(1) == Pt.new(1), Pt.new(1) == 1
h = Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
x = 1
1000.times { x = h.model.advance(x) }
p x
