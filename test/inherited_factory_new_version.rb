# A class method ending in a bare `new`, copied into a subclass, answers
# what the class's own `self.new` answers once a lambda's class body has
# made it: the copy's return is the call's, not a pinned instance.
class A
  def initialize(x = 0) = (@x = x)
  attr_reader :x
  def self.make = new
end
class B < A
end
class C < A
  def self.make = new
end
l = -> { class A; def self.new(*a) = super(7); end; nil }
m = -> { class B; def self.new = :b_own; end; nil }
p A.make.x, B.make.x, C.make.x
l.call
p A.make.x, B.make.x, C.make.x
m.call
p A.make.x, B.make, C.make.x
p [A.make.class, B.make.class, C.make.class]

class D
  def self.make = new
end
class E < D
end
k = -> { class D; def self.new = :made; end; nil }
send(:define_singleton_method, :new) { 1 } if ARGV.size > 99
p D.make.class, E.make.class
k.call
p D.make, E.make
