# A superclass built by a method whose class block includes a module defined
# after the header.
class Base
end

def make(b)
  k = Class.new(b)
  k.class_eval { include Later }
  k
end

class S < make(Base)
end

module Later
end
p S.new
