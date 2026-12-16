# A statement `if defined?(K)` whose K resolves at compile time takes its
# then arm alone, as inference types it; an else arm of another type
# is dead, not returned from the method.

module M; X = 1; end

def tail
  defined?(M::X) ? 1 : "s"
end

def tail_if
  if defined?(ObjectSpace::WeakMap)
    1
  else
    "s"
  end
end

def tail_unless
  unless defined?(M::X)
    "s"
  else
    2
  end
end

def ladder(v)
  if v > 10
    :big
  elsif defined?(M::X)
    v
  else
    "s"
  end
end

def late
  defined?(Later) ? 1 : "s"
end

class C
  def self.new(*a)
    defined?(ObjectSpace::WeakMap) ? super : {}
  end

  def initialize(x = 0)
    @x = x
  end
  attr_reader :x
end

class D < C; end

p tail
p tail_if
p tail_unless
p ladder(20), ladder(3)
p late
Later = 5
p late
p C.new.class
p C.new(4).x
p D.new(5).class
