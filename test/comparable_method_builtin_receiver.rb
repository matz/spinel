# A method the program adds to Comparable, called on a builtin receiver
# that does not define the name, with private namesakes elsewhere and a
# reopening of Integer and String that define one of the names
class Numeric
end

module Comparable
  def near(o) = (self == o ? :same : :diff)
  def tag2 = [:cmp, self.class]
  def tag = [:cmp, self.class]
  def both = :cmp
  private def hidden = :hidden
end

class Scalar < Numeric
  include Comparable
end

class Other
  private

  def tag = :priv
  def near(o) = :priv
  def tag2 = :priv
end

class Integer
  def tag = [:int]
  def both = :int
end

class String
  def tag = [:str]
end

p 3.public_send(:near, 3)
p "a".public_send(:near, "a")
p "s".public_send(:tag2)
p 2.public_send(:tag2)
p 3.send(:near, 4)
p 1.5.tag
p :s.public_send(:tag)
p 3.tag, "x".tag
p 3.near(3), "a".near("b")
p (2**70).both, 3.both, 1.5.both
begin
  p 3.public_send(:hidden)
rescue NoMethodError => e
  p e.class
end
p (2**70).send(:both), 3.public_send(:both), 1.5.public_send(:both)
