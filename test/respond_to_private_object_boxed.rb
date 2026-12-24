class Object; private def top = "t"; end
class D; def top = "d"; end
xs = [D.new, Object, 3]
p xs.map { |x| x.respond_to?(:top) }
p Object.new.respond_to?(:top)
