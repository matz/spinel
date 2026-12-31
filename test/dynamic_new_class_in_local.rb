# A class held in a local whose reads only inspect it, among them the last
# statement of an each_key block, reaches no `@k.new(v)`: the initializers take
# nothing from it, and Holder's model stays the one class pointer Base.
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
def names(h)
  out = []
  h.each_key do |k|
    t = k.class
    if t.equal?(String) then out << "s"
    else u = t
    end
    out << u.name if u
  end
  out
end
p names({1 => 2, "a" => 3})
h = Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
x = 1
1000.times { x = h.model.advance(x) }
p x
