# A class with Comparable on its singleton chain (extend Comparable, include
# Comparable in its class << self, K.extend(Comparable), a module that
# brings it, a superclass that has it) is a Comparable itself.
class V
  extend Comparable
  def self.<=>(o) = 5 <=> o
end
class W
  class << self
    include Comparable
  end
end
class X; end
X.extend(Comparable)
class Y; end
class V2 < V; end
module MC; include Comparable; end
class Z; extend MC; end
module Mod; extend Comparable; end
all = [V, W, X, Y, V2, Z, Mod, Comparable, Integer, String]
all.each { |k| p [k, k.is_a?(Comparable), Comparable === k, k.kind_of?(Comparable), k.instance_of?(Comparable)] }
p V.is_a?(Comparable), W.is_a?(Comparable), X.is_a?(Comparable), Y.is_a?(Comparable), V2.is_a?(Comparable)
p Z.is_a?(Comparable), Mod.is_a?(Comparable), Integer.is_a?(Comparable)
p Comparable === V, Comparable === Y, Comparable === Mod
p all.grep(Comparable)
p all.select { |k| case k when Comparable then true else false end }
p all.map { |k| [1, "a", k].count { |e| e.is_a?(Comparable) } }
