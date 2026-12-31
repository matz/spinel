# A class a computed const_get answers, held in a local that is only asked its
# name and what it responds to, reaches no `@k.new(v)`: x stays an Integer.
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
def lookup(path)
  k = begin
    Object.const_get(path)
  rescue NameError
    nil
  end
  return "none" unless k
  k.respond_to?(:zork_create) ? "custom" : k.name
end
p lookup(ARGV[0] || "String"), lookup(ARGV[1] || "Nope")
h = Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
x = 1
1000.times { x = h.model.advance(x) }
p x
