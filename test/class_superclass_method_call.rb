# A superclass written as the call of a method that names a class.
class Base
  def hi = "base"
end

def parent = Base

class A < parent
end

p A.new.hi
