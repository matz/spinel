# Keywords a super hands to Object#initialize count as one argument where there are any, and as none where not.
class Kaa
  def initialize(*a, **k)
    super
    @a = 1
  end
end
p Kaa.new.class
p((Kaa.new(1) rescue $!.message))
p((Kaa.new(a: 1) rescue $!.message))
class Kbb
  def initialize(*a, **k)
    super(*a, **k)
    @a = 1
  end
end
p Kbb.new.class
p((Kbb.new(a: 1) rescue $!.message))
class Kcc
  def initialize(*a)
    super
    @a = 1
  end
end
p Kcc.new.class
p((Kcc.new(1) rescue $!.message))
module Mdd
  attr_reader :m
  def initialize(*args, name: "d", **opts, &blk)
    super(*args, **opts, &blk)
    @m = name
  end
end
class Odd
  include Mdd
end
class Pdd
  prepend Mdd
  attr_reader :a
  def initialize(a, k: 1) = @a = [a, k]
end
p Odd.new.m, Odd.new(name: "n").m, (Odd.new(zz: 1) rescue $!.message), Pdd.new(1, k: 4).a, Pdd.new(2, name: "q").m, (Odd.new(1, 2) rescue $!.message)
class Kee
  attr_reader :o
  def initialize(a: 1, **o)
    super(**o)
    @o = [a, o]
  end
end
p Kee.new.o, Kee.new(a: 2).o, (Kee.new(b: 3) rescue $!.message)
class Lee
  def initialize(x:) = super(x: x)
end
p((Lee.new(x: 1) rescue $!.message))
class Nee
  def initialize(x:, **) = super(**)
end
p Nee.new(x: 1).class, (Nee.new(x: 1, y: 2) rescue $!.message)
