# A lookup before the first include has no definition to capture.
module Lists
  include Enumerable
end
class Plain
end
class Blank < BasicObject
end

klass = ARGV.empty? ? Plain : Blank
begin
  klass.instance_method(:map)
rescue NameError => e
  p e.name, e.receiver
end
klass = ARGV.empty? ? Blank : Plain
begin
  klass.instance_method(:map)
rescue NameError => e
  p e.name, e.receiver
end

class Plain
  include Lists
end
class Blank
  include ::Enumerable
end

# Re-including the same module leaves it behind Parent's definition.
module Later
end
class Parent
  def count = :parent
end
class Child < Parent
  include Later
end
target = ARGV.empty? ? Child : Parent
read = -> { target.instance_method(:count) }
p read.call.owner
class Parent
  include Enumerable
end
module Later
  include Enumerable
end
class Child
  include Lists
end
p read.call.owner
