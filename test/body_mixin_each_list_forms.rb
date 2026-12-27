# A list of modules the compiler can tell mixes in one at a time: a frozen
# constant looked up as Ruby looks it up, `.freeze`, `+`, a splat, a module
# path, and `include(*LIST)`.

module A; def a = 1; end
module X; def x = 3; end
module N
  module A; def a = :na; end
  module B; def b = 2; end
  M = [A, B].freeze
  class Outer
    M.each { |m| include m }
  end
  class Own
    M = [B].freeze
    M.each { |m| include m }
  end
  class Splat
    include(*M)
  end
end
p N::Outer.ancestors.take(3), N::Outer.new.a, N::Outer.new.b
p N::Own.ancestors.take(2), N::Splat.ancestors.take(3), N::Splat.new.a

F1 = [A].freeze
F2 = [X].freeze
class Frozen
  M = [A].freeze
  M.each { |m| include m }
end
class Plus
  M = (F1 + F2).freeze
  M.each { |m| include m }
end
class Inline
  [X, *F1].each { |m| include m }
end
class Path
  [X, N::B].each { |m| include m }
end
class Kern
  [A, Comparable].freeze.each { |m| include m }
end
class Twice
  [A, X, A].freeze.each { |m| include m }
end
p Frozen.ancestors.take(3), Plus.ancestors.take(3), Inline.ancestors.take(3)
p Path.ancestors.take(3), Kern.ancestors.take(3), Twice.ancestors.take(3)

module P1; def who = [:p1, super]; end
module P2; def who = [:p2, super]; end
class Pre
  M = [P1, P2].freeze
  M.each { |m| prepend m }
  def who = :own
end
class PreSplat
  M = [P1, P2].freeze
  prepend(*M)
  def who = :own
end
p Pre.new.who, PreSplat.new.who

module E1; def e1 = :e1; end
module E2; def e2 = :e2; end
class Ext
  M = [E1, E2].freeze
  M.each { |m| extend m }
end
class ExtSplat
  M = [E1, E2].freeze
  extend(*M)
end
p Ext.e1, Ext.e2, ExtSplat.e1, ExtSplat.e2

class Lit
  include(*[A, X])
end
class Mixed
  include X, *F1
end
p Lit.ancestors.take(3), Mixed.ancestors.take(3)

module H1; def self.included(b) = p([:h1, b]); end
module H2; def self.included(b) = p([:h2, b, b.include?(H1)]); end
class Hooks
  M = [H1, H2].freeze
  M.each { |m| include m }
end
module H3; def self.included(b) = p([:h3, b]); end
module H4; def self.included(b) = p([:h4, b]); end
class HookSplat
  M = [H3, H4].freeze
  include(*M)
end

# the list is also read in a method, and a subclass inherits the modules
class Base
  MODULES = [A, X].freeze
  def self.without(*ms) = MODULES - ms
  MODULES.each { |m| include m }
end
class Sub < Base
  def a = super + 10
end
p Base.without(X), Sub.new.a, Sub.new.x, Sub.ancestors.take(4)

# a name the class defines is the class's own module
class Shadow
  module D1; def d = :inner; end
  [D1, X].each { |m| include m }
end
module D1; def d = :top; end
p Shadow.new.d, Shadow.ancestors.take(3), Shadow.include?(::D1)
