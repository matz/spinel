# A constant assigned a Struct class through a local (`Context = _ =
# Struct.new(..)`) is found by its path when a class elsewhere has the same
# leaf name.
module A
  class Context
  end
end

module B
  Context = _ = Struct.new(:v)
  def self.make(x) = Context.new(x)
end

module C
  Context = tmp = Struct.new(:w)
  p tmp == Context
end

p B::Context.new(1).v
p B.make(2).v
p C::Context.new(3).w
p A::Context.new.class == A::Context
