# A superclass built by a method whose class block changes the visibility
# under a condition.
class Base
end

def make(b, flag)
  k = Class.new(b) { private if flag }
  k.attr_reader :v
  k
end

class S < make(Base, true)
end
p S.new.v
