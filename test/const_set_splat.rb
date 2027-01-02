# const_set with the splat of a literal list is the call written without it: the constant is read by its name
class A; def hi = :hi; end
Object.const_set(*[:Foo, A])
p Foo, Foo.new.hi
A.const_set(*[:BAR, 3])
p A::BAR
A.const_set(*%w[STR text])
p A::STR
A.const_set(:ONE, *[1])
A.const_set(*[:TWO], 2)
A.const_set(*[], *[:THREE], *[], *[3])
p A::ONE, A::TWO, A::THREE
A.const_set(*[:OPTS, a: 1, b: 2])
p A::OPTS, A::OPTS[:b]
x = A.const_set(*[:FOUR, 4])
p x
module M
  const_set(*[:IN, 5])
  self.const_set(*[:IN2, 6])
  p IN, IN2
  class Inner; end
end
M::Inner.const_set(*[:DEEP, [1]])
p M::Inner::DEEP, M.constants.sort
A.const_set(*[:Klass, Class.new { def go = 1 }])
p A::Klass.new.go, A::Klass
begin; A.const_set(*[:X]); rescue ArgumentError => e; puts e.message; end
begin; A.const_set(*[:X, 1, 2]); rescue ArgumentError => e; puts e.message; end
begin; A.const_set(*[]); rescue ArgumentError => e; puts e.message; end
begin; A.const_set(*[:low, 1]); rescue NameError => e; puts e.message; end
module Kinds
  Base = Struct.new(:v)
  const_set(*[:Child, Class.new(Base) { def twice = v * 2 }])
end
p Kinds::Child.new(4).twice
