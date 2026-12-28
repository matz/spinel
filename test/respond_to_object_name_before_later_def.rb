# respond_to? of a name every object has (==, to_s, inspect, frozen?) that
# runs before the class's own def or visibility word of that name: Object's
# public method answers there. After the def and the word, the class's own
# visibility answers.

class A1; end
p A1.new.respond_to?(:==)
class A1
  def ==(o) = true
  private :==
end
p A1.new.respond_to?(:==)

class A2; end
p A2.new.respond_to?(:frozen?)
class A2
  def frozen?(*a) = true
  private :frozen?
end
p A2.new.respond_to?(:frozen?)

# a call in a method body, which runs before and after the later def
class A3; def q = respond_to?(:inspect); def r = respond_to?(:inspect, true); end
p [A3.new.q, A3.new.r]
class A3; private def inspect = "i"; end
p [A3.new.q, A3.new.r]
class A3; public :inspect; end
p A3.new.q

# a def in a method body that does not run until it is called
class A4; def self.mk = (private def to_s = "a"); end
def a4(o) = o.respond_to?(:to_s)
p a4(A4.new)
A4.mk
p a4(A4.new)

# a later public def of a name every object has, and of one no object has
class A7; end
p [A7.new.respond_to?(:to_s), A7.new.respond_to?(:foo)]
class A7; def to_s = "x"; def foo = 1; end
p [A7.new.respond_to?(:to_s), A7.new.respond_to?(:foo)]

# a private def of such a name with a later `public` word: private until the
# word runs
class A8; def inspect = "c"; private :inspect; end
def a8(o) = o.respond_to?(:inspect)
p [A8.new.respond_to?(:inspect), a8(A8.new)]
class A8; public :inspect; end
p [A8.new.respond_to?(:inspect), a8(A8.new)]
class A9; def ==(o) = true; private :==; end
p A9.new.respond_to?(:==)
class A9; public :==; end
p A9.new.respond_to?(:==)

# a def and remove_method of the name in BasicObject: the class's chain alone does not tell the answer
class BasicObject; def instance_eval(*) = 1; remove_method :instance_eval; end
class A10; end
p A10.new.respond_to?(:instance_eval)
class A10; def instance_eval = 2; private :instance_eval; end
p A10.new.respond_to?(:instance_eval)
