# A send runs the class method whose body makes the alias. Where a call the record does not follow stands beside it, the
# alias could answer before it is made. (CRuby prints own other.)
class A
  def m = "own"
  def o = "other"
  def self.rename
    alias_method(:m, :o)
    nil
  end
end
puts A.new.m
A.send(:rename)
puts A.new.m
