# An include can be the first answer or precede an inherited method.
# spinel: defer-refusals: 2:missing Parent builtin
# spinel: defer-message: instance_method of a builtin method
class Parent
  def map = :parent
end
class Child < Parent
end
class Empty
end
module Lists
  include Enumerable
end

klass = ARGV.empty? ? Empty : Child
lookup = -> { klass.instance_method(:map) }
begin
  lookup.call
rescue NameError
  puts "missing"
end
child = ARGV.empty? ? Child : Empty
read = -> { child.instance_method(:map) }
puts read.call.owner
class Child
  include Lists
end
begin
  read.call
rescue NotImplementedError
  puts "builtin"
end
class Empty
  include Enumerable
end
lookup.call
