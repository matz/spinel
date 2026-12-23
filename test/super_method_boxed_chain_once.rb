class Base
  def read = 1
end
class Child < Base
  def read = 2
end
class Leaf < Child
  def read = 3
end

# Safe navigation has already evaluated the first parent.
value = Child.new
value = Leaf.new unless ARGV.empty?
value = 1 if ARGV.size > 99
p((p(:once); value).method(:read).super_method&.super_method&.call)
