# An alias of the class method runs the body that makes the instance method's alias. (CRuby prints own other.)
class A
  def m = "own"
  def o = "other"
  def self.rename
    alias_method(:m, :o)
    nil
  end
  class << self; alias change rename; end
end
puts A.new.m
A.change
puts A.new.m
