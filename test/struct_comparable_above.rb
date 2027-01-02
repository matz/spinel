# spinel: share
# Comparable's `==` comes before Struct's where a module the class includes, or
# a class above it, brings Comparable: `<=>` decides, not the members, for `!=`
# too. `eql?` still compares the members.

module ByAbs
  include Comparable
  def <=>(o) = o.is_a?(Struct) ? x.abs <=> o.x.abs : nil
end
class Mixed < Struct.new(:x)
  include ByAbs
end
class MixedBelow < Mixed
end
class Own < Struct.new(:x)
  include Comparable
  def <=>(o) = o.is_a?(Struct) ? x.abs <=> o.x.abs : nil
end
class Below < Own
end
class Late < Struct.new(:x)
  include Comparable
end
class LateBelow < Late
  def <=>(o) = 0
end

p Mixed.new(1) == Mixed.new(-1), Mixed.new(1) != Mixed.new(-1), Mixed.new(1) == Mixed.new(2)
p MixedBelow.new(1) == MixedBelow.new(-1), MixedBelow.new(1) != MixedBelow.new(-1)
p Own.new(1) == Own.new(-1), Below.new(1) == Below.new(-1), Below.new(1) != Below.new(-1), Below.new(1) == Below.new(2)
p LateBelow.new(1) == LateBelow.new(2), LateBelow.new(1) != LateBelow.new(2)
p Mixed.new(1).eql?(Mixed.new(-1)), Mixed.new(1).eql?(Mixed.new(1)), Below.new(1).eql?(Below.new(-1)), Below.new(1).eql?(Below.new(1))
all = [Mixed.new(-1), MixedBelow.new(-1), Own.new(-1), Below.new(-1), Mixed.new(2), nil, 1]
p all.map { |o| Mixed.new(1) == o }, all.map { |o| Below.new(1) == o }, all.map { |o| Below.new(1) != o }
p all.map { |r| r == Below.new(1) }, all.index(Below.new(1))

# A Struct with no Comparable above it compares its members as before.
class Bare < Struct.new(:x)
end
class BareBelow < Bare
end
p Bare.new(1) == Bare.new(1), Bare.new(1) == Bare.new(-1), BareBelow.new(1) == BareBelow.new(1), BareBelow.new(1) != BareBelow.new(-1)
