# a prepended module's initialize reaches by super the method that
# `alias initialize set` makes of the class's own def
module Q
  def initialize(*a, **o, &b)
    super
    @v = [:q, @v]
  end
end
class K
  prepend Q
  attr_reader :v
  def set(k:) = @v = [k]
  alias initialize set
end
p K.new(k: 3).v

module Twice
  def initialize(x) = super(x * 2)
end
module Plus
  def initialize(x) = super(x + 1)
end
class N
  prepend Twice
  prepend Plus
  attr_reader :v
  def set(x) = @v = x
  alias_method :initialize, :set
end
class S < N
  def initialize(y) = super(y + 10)
end
p N.new(3).v, S.new(3).v
n = N.new(1)
n.set(9)
p n.v

# a prepend in a later body
class L
  attr_reader :v
  def set(x) = @v = x
  alias initialize set
end
p L.new(1).v
class L
  prepend Twice
end
p L.new(1).v

# the alias of an inherited def
class P
  attr_reader :v
  def initialize(x) = @v = [:p, x]
  def pset(x) = @v = [:pset, x]
end
class I < P
  prepend Plus
  alias initialize pset
end
p I.new(2).v

# an alias after the prepend takes the module's method of the name, whose
# super is the class's own
LOG = []
module Both
  def initialize(*a) = (LOG << [:init, a]; super)
  def set(*a) = (LOG << [:mod, a]; super)
end
class A
  prepend Both
  def set(a = 1, *r) = LOG << [:own, a, r]
  alias initialize set
end
A.new
p LOG
LOG.clear

class C < P
  prepend Both
  def pset(x) = LOG << [:cset, x]
  alias initialize pset
  def pset(x) = LOG << [:later, x]
end
C.new(5).pset(6)
p LOG

# the aliased def calls super, and the class defines its name again
REDEF = []
module AheadOfSet
  def set(*a)
    REDEF << [:ahead, a]
    super
  end
end
class SetBase
  def set(*a) = REDEF << [:base, a]
end
class SetAgain
  def set(a = 1, *r)
    super if defined?(super)
    REDEF << [:set, a, r]
  end
  alias initialize set
  prepend AheadOfSet
  def set(*) = REDEF << :newset
end
class SetAgainBelow < SetBase
  def set(a = 1, *r)
    super
    REDEF << [:set, a, r]
  end
  alias initialize set
  prepend AheadOfSet
  def set(*a) = (REDEF << :newset; super)
end
SetAgain.new
p REDEF.slice!(0..)
SetAgainBelow.new.set(3)
p REDEF
