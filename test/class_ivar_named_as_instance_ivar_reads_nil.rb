# A class's own @x is nil until a class-level write, even where its
# instances' @x of the same name is an Integer or Float every initialize
# assigns: a class method, a lambda or proc made in the class body, and a
# `class << self` method read the class's, not the instances'.
class A
  def initialize(a) = @a = a
  PR = lambda { @a }
  def get = PR.call
  def self.g = @a
end
p A.new(5).get
p A.g
class C
  def initialize = @d = 1.5
  PR = proc { @d }
  p PR.call
end
p C.new.instance_variable_get(:@d)
class A
  def initialize = (@a = 1; @f = 2.5)
  p @a
  p @f
  class << self
    def g = @a
    def h = @f
  end
  def self.k = @a.nil? ? "nil" : @a + 1
  def self.set = (@a = 9; @f = 1.0)
end
A.new
p A.g, A.h, A.k
A.set
p A.g, A.h, A.k
p A.new.instance_variable_get(:@a)
x = A.g
p x.to_s
