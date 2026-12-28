# `prepend A; prepend P`, where P's body prepends A, puts P right behind A in
# the chain, also where the two words stand in two bodies of the class.
module A
  def go = [:A, *super]
end
module X
  def go = [:X, *super]
end
module P
  prepend A
  def go = [:P, *super]
end

class K1; def go = [:K]; end
class K1; prepend A; end
class K1; prepend P; end
p K1.new.go, K1.ancestors.first(3)

# a mixin and definitions between the words
class K2
  def go = [:K]
  prepend A
  prepend X
  attr_reader :one
end
LIMIT = 3
class Other
  def go = [:Other]
end
class K2
  def two = 2
  prepend P
  def three = 3
end
p K2.new.go, K2.ancestors.first(4), K2.new.three, Other.new.go

# P written between them
class K3; def go = [:K]; prepend A; end
module Q
  prepend A
  def go = [:Q, *super]
end
class K3; prepend Q; end
p K3.new.go, K3.ancestors.first(3)

# include, and extend
class Base
  def go = [:Base]
  def self.go = [:sBase]
end
class K4 < Base; include A; extend A; end
class K4; include P; extend P; end
p K4.new.go, K4.ancestors.first(4), K4.go

# with P's word first, the order stands
class K5; def go = [:K]; prepend P; end
class K5; prepend A; end
p K5.new.go, K5.ancestors.first(3)

# a module's own two bodies
module Host; def go = [:Host]; end
module Host; prepend A; end
module Host
  private def hidden = 1
  prepend P
end
class K7; include Host; end
p K7.new.go, K7.ancestors.first(4)
