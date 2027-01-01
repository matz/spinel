# `default` and the method_defined? family on a value of one of several classes that define them.
class Unit
  def initialize(n) = @n = n
end

class Forest < Unit
  def default = @n + 1
  def public_method_defined?(x) = x + @n
  def private_method_defined? = @n
end

class Learner < Unit
  def default = @n + 2
  def public_method_defined?(x) = x * @n
  def private_method_defined? = -@n
end

class Holder
  def initialize(unit) = @unit = unit
  attr_reader :unit
end

h = Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
p h.unit.default
begin
  p h.unit.public_method_defined?(5)
rescue NoMethodError => e
  puts e.message
end
begin
  p h.unit.private_method_defined?
rescue NoMethodError => e
  puts e.message
end

p Hash.new(7).default
p({}.default)
