# a `new` of an empty container in a condition still runs: it may be private by then, or take a `capacity:`
def size = (p(:size); 3)
p(Hash.new(capacity: size) ? :a : :b)
if Hash.new(capacity: size) then p :c end
p(Array.new ? 1 : 2, Hash.new ? 3 : 4, !Array.new, (Array.new && 5))

def list
  p(Array.new ? :a : :b)
rescue NoMethodError => e
  p e.class
end

def table
  p(Hash.new ? :a : :b)
rescue NoMethodError => e
  p e.class
end

list
table
class Array; private_class_method :new; end
class Hash; private_class_method :new; end
list
table
class Array; public_class_method :new; end
list
