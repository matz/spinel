# super and break beside a subclass's override of a method of Object's
# given a block.

# a super through a module, the subclass never constructed
class Object
  def stride
    yield 1
    42
  end
end
module Strider
  def stride
    super
    :strider
  end
end
class Walker
  def go = stride { |x| p x }
end
class Hiker < Walker
  include Strider
  def stride
    super
    :hiker
  end
end
p Walker.new.go

# ...and constructed, directly and as a subclass's instance
class Object
  def march
    yield 1
    42
  end
end
module Marcher
  def march
    super
    :marcher
  end
end
class Scout
  def go = march { |x| p x }
end
class Ranger < Scout
  include Marcher
  def march
    super
    :ranger
  end
end
class Guide < Ranger; end
p Scout.new.go, Guide.new.go

# a super with a block of its own in the middle of the chain
class Object
  def climb
    yield 1
    42
  end
end
class Climber
  def go = climb { |x| p x }
end
module Rope
  def climb
    r = super { |y| y }
    :rope
  end
end
class Belayed < Climber
  include Rope
  def climb
    super
    :belayed
  end
end
p Climber.new.go
p Belayed.new.go

# the call's value around a `break` is the method's that ran
class Object
  def pick
    yield 1
    Keeper.new(42)
  end
end
class Keeper
  attr_reader :v
  def initialize(v = 7) = @v = v
  def go
    x = self.pick { |n| break self if n < 0 }
    x.v
  end
end
class Curator < Keeper
  def pick
    yield 2
    Keeper.new(43)
  end
end
p Keeper.new.go, Curator.new.go

class Object
  def scan_all
    yield 1
    nil
  end
end
class Reader
  def go
    x = scan_all { |n| break :stop if n < 0 }
    p x
  end
  def stop
    x = self.scan_all { |n| break n if n > 0 }
    p x
  end
end
class Skimmer < Reader
  def scan_all
    yield 2
    7
  end
end
Reader.new.go
Reader.new.stop
Skimmer.new.go
Skimmer.new.stop

# the `&` block runs after the positional and keyword arguments
class Object
  def gather(*v, **kw, &blk) = [:object, kw, blk.call(1)]
end
class Gatherer
  def maker(h) = (h[:k] = 100; ->(v) { v })
  def go
    h = {k: 2}
    p gather(**h, &maker(h))
  end
  def own
    h = {k: 2}
    p self.gather(**h, &maker(h))
  end
end
class Hoarder < Gatherer
  def gather(a = 0, *r, z: 1, **kw, &blk) = [:hoarder, a, r, z, kw, blk.call(2)]
end
[Gatherer, Hoarder].each do |k|
  k.new.go
  k.new.own
end
