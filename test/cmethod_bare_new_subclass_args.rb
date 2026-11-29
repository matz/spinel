# Bare `new(...)` in a class method builds the receiving class, so only
# descendants that can actually reach the class method get arms (and have
# their `initialize` bound from the call). A subclass that overrides the
# class method without calling `super` never reaches the parent's `new(...)`,
# even when its own `initialize` takes a different type; a subclass that
# inherits the class method or reaches it via `super` or an alias widens its
# `initialize` parameter and matches CRuby's answer or runtime error.
class Base
  def self.make(x) = new(x)
  class << self
    alias build make
  end
  def initialize(x) = (@x = x)
  def val = @x
end

# Overriding subclass (and its subclasses): never reach Base.make.
class Overrider < Base
  def initialize(h) = (@h = h)
  def self.make(h) = h
  def self.build(h) = h
end

class GrandOverrider < Overrider
  def initialize(h) = (@h = h)
end

class GrandSuperToOverrider < Overrider
  def initialize(h) = (@h = h)
  def self.make(h) = super(h)
  def self.build(h) = super(h)
end

# Subclass that overrides `make` but not `build` (alias on Base): reaches Base.make via `build`.
class AliasReach < Base
  def initialize(h) = (@h = h)
  def val = @h
  def self.make(h) = h
end

# Subclass that inherits Base.make (unused directly) with another initialize type.
class UnusedInherit < Base
  def initialize(h) = (@h = h)
end

# Subclass that reaches Base.make via `super`, accepting the argument.
class SuperAccept < Base
  def initialize(h) = (@h = h)
  def val = @h
  def self.make(x) = super(x)
end

# Grandchild inheriting SuperAccept.make -> reaches Base.make via `super`.
class GrandSuperAccept < SuperAccept
  def initialize(h) = (@h = h)
  def val = @h
end

# Subclasses reaching Base.make (inherited and via `super`) whose initialize
# raises at runtime on a String argument (matching CRuby).
class InheritKeys < Base
  def initialize(h) = (@h = h.keys)
  def val = @h
end

class SuperKeys < Base
  def initialize(h) = (@h = h.keys)
  def val = @h
  def self.make(x) = super(x)
end

class SuperAdd < Base
  def initialize(n) = (@n = n + 1)
  def val = @n
  def self.make(x) = super(x)
end

# Subclass reaching Base.make with mismatched arity.
class AritySub < Base
  def initialize(a, b) = (@a = a; @b = b)
end

# Equivalent spelling: self.new(x) and self-default initialize with overriding subclass.
class SelfNewBase
  def self.make(x) = self.new(x)
  def initialize(x) = (@x = x)
end
class SelfNewSub < SelfNewBase
  def initialize(h) = (@h = h)
  def self.make(h) = h
end

class DefaultBase
  def self.make(x) = new(x)
  def def_d = 1
  def initialize(x, d = def_d) = (@x = x; @d = d)
end
class DefaultSub < DefaultBase
  def initialize(h) = (@h = h)
  def self.make(h) = h
end

# Module extend overrides (with and without super, plus late extend).
module PlainExt
  def make(h) = h
  def build(h) = h
end
module SuperExt
  def make(x) = super(x)
end
class ExtOverrider < Base
  extend PlainExt
  def initialize(h) = (@h = h)
end
class ExtSuper < Base
  extend SuperExt
  def initialize(h) = (@h = h)
  def val = @h
end
class LateExt < Base
  def initialize(h) = (@h = h)
  def val = @h
end

# Unrelated singleton alias on parent (`alias alt other`) must not keep an
# overriding subclass reachable for `make`.
class UnrelatedAliasBase
  def self.make(x) = new(x)
  def self.other = :ok
  class << self
    alias alt other
  end
  def initialize(x) = (@x = x)
end
class UnrelatedAliasSub < UnrelatedAliasBase
  def self.make(h) = h
  def initialize(h) = (@keys = h.keys)
end

Overrider.new({ a: 1 })
GrandOverrider.new({ a: 1 })
GrandSuperToOverrider.new({ a: 1 })
AliasReach.new({ a: 1 })
UnusedInherit.new({ a: 1 })
p SuperAccept.new({ a: 1 }).val
p GrandSuperAccept.new({ a: 1 }).val
p InheritKeys.new({ a: 1 }).val
p SuperKeys.new({ a: 1 }).val
p SuperAdd.new(1).val
AritySub.new(1, 2)
SelfNewSub.new({ a: 1 })
DefaultSub.new({ a: 1 })
ExtOverrider.new({ a: 1 })
p ExtSuper.new({ a: 1 }).val
LateExt.new({ a: 1 })

le = LateExt.make("before")
p [le.class, le.val]
LateExt.extend(PlainExt)

p Base.make("hi").class
p Overrider.make({ b: 2 })
p GrandOverrider.make({ c: 3 })
p GrandSuperToOverrider.make({ d: 4 })
a = AliasReach.build("hi")
p [a.class, a.val]
s = SuperAccept.make("hi")
p [s.class, s.val]
g = GrandSuperAccept.make("hi")
p [g.class, g.val]
p (InheritKeys.make("hi") rescue $!.class)
p (SuperKeys.make("hi") rescue $!.class)
p (SuperAdd.make("hi") rescue $!.class)
p (AritySub.make("hi") rescue $!.class)
p SelfNewBase.make("hi").class
p DefaultBase.make("hi").class
p ExtOverrider.make({ e: 5 })
es = ExtSuper.make("hi")
p [es.class, es.val]
p LateExt.make({ f: 6 })

# Dynamic class receiver and nil argument.
[Base, SuperAccept, Overrider].each do |k|
  r = k.make("dyn")
  p [k, r.class, r.respond_to?(:val) ? r.val : r]
end
p [Base.make(nil).class, SuperAccept.make(nil).val]
UnrelatedAliasSub.new({ a: 1 })
p [UnrelatedAliasBase.make("hi").class, UnrelatedAliasSub.alt, UnrelatedAliasSub.make({ b: 2 })]
