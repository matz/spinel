# respond_to? and method_defined? asked before the class's first def of a
# name, which a later undef_method takes away again: no method of the
# program's is there yet, so the answer is false (or the builtin's).

class C; end
p C.new.respond_to?(:map), C.method_defined?(:map)
class C; def map = 1; undef_method :map; end

class D; end
p D.new.respond_to?(:to_s), D.method_defined?(:foo), D.new.respond_to?(:foo)
class D; def foo = 1; def to_s = "d"; undef_method :foo, :to_s; end

# a def, an undef and a def again, all after the query
class E; end
p E.new.respond_to?(:inspect), E.method_defined?(:bar), E.new.respond_to?(:bar)
class E; def bar = 1; def inspect = "e"; undef_method :bar, :inspect; def bar = 2; end
p E.new.respond_to?(:bar), E.method_defined?(:bar), E.new.bar

# a remove_method in Object leaves Object's builtin to_s
class Object; def to_s = "o"; remove_method :to_s; end
class F; end
p F.public_method_defined?(:to_s), F.new.respond_to?(:to_s)
class F; def to_s = "f"; undef_method :to_s; end
p F.public_method_defined?(:to_s), F.new.respond_to?(:to_s)

# a remove_method in BasicObject takes the builtin instance_eval away
class BasicObject; def instance_eval(*) = 1; remove_method :instance_eval; end
class G; end
p G.new.respond_to?(:instance_eval), G.public_method_defined?(:instance_eval)
class G; def instance_eval = 2; undef_method :instance_eval; end
p G.new.respond_to?(:instance_eval)
