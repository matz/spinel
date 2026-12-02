# A class or module value held in a local that a branch also sets to nil
# answers the Module and Class methods as the plain class value does, and
# the local holding nil still raises NoMethodError for them.

class Shape
  SIDES = 4
  @@made = 0
  def area; 1; end
end
module Paint; end
class Square < Shape; end

k = Shape
k = nil if ARGV.size > 99
m = Paint
m = nil if ARGV.size > 99

p k.singleton_class?
p k.class_eval { 5 }
p k.class_exec(2) { |x| x * 3 }
p k.module_eval { const_get(:SIDES) }
p k.module_exec { self }
p m.singleton_class?
p m.module_eval { 7 }
p m.class_eval { name }
p k.instance_method(:area).name
p k.class_variable_set(:@@made, 4)
p k.class_variable_get(:@@made)
p k.const_defined?(:SIDES)
p k.method_defined?(:area)
p k.ancestors.first
p k.name
p Square < k

# the local holding nil: NoMethodError, the block not run
n = Shape
n = nil if ARGV.size < 99
begin
  n.class_eval { puts "not run" }
rescue NoMethodError => e
  puts e.message
end
begin
  n.singleton_class?
rescue NoMethodError => e
  puts e.message
end
begin
  n.instance_method(:area)
rescue NoMethodError => e
  puts e.message
end

# inside a method
def probe(flag)
  c = Square
  c = nil if flag
  return :none if c.nil?
  [c.singleton_class?, c.class_eval { superclass }, c.instance_method(:area).owner]
end
p probe(false)
p probe(true)
