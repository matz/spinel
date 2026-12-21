# The first parent is selected by the live definition. The next lookup
# must use the function that the saved parent actually holds.
class Base
  def read = :original
end
class Child < Base
  def read = :child
  def optional = :child
end
class Leaf < Child
  def read = :leaf
end
class Base
  define_method(:read) { :installed } if ARGV.empty?
  define_method(:optional) { :optional } unless ARGV.empty?
end

[Child.new, Leaf.new].each do |obj|
  value = obj
  value = 1 if ARGV.length > 99
  parent = value.method(:read).super_method
  p parent.call, parent.super_method&.call
  p value.method(:optional).super_method&.call
end
