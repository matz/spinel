# respond_to? after `class Object; private :methods; end`.

class Object; private :methods; end
p 1.respond_to?(:methods), "s".respond_to?(:methods), Object.new.respond_to?(:methods)
p [1, "a", nil, Object.new].map { |x| x.respond_to?(:methods) }
p 1.respond_to?(:methods, true)
p 1.send(:methods).class
