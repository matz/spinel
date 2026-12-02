require "delegate"
class Pt
  def initialize(x) = @x = x
  def x = @x
end
d = SimpleDelegator.new(Pt.new(1))
p d.private_methods.include?(:x)
p d.frozen?
d.freeze
p d.frozen?, d.__getobj__.frozen?
p d.respond_to?(:freeze), d.respond_to?(:x)
