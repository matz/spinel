# `require "json"` alone boxes no Integer of the program's: json.rb looks a class
# up by a computed name and compares the classes of a Hash's keys.
require "json"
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
puts JSON.generate({"a" => 1})
h = Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
x = 1
1000.times { x = h.model.advance(x) }
p x
