# A subclass's <=> that writes the Array it compares, on an Array whose
# elements are typed as a base class: max calls `best <=> candidate`, as
# CRuby does, and answers the element it compared,
# and sort! leaves the sorted copy, whatever the <=> wrote meanwhile (as
# CRuby). The copy's length bounds what sort! reads back. Each case also
# shows that the subclass's <=> ran, not the base's.
class Coin
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = w <=> o.w
end

class Gold < Coin
  def <=>(o)
    COINS[1] = mk(99)
    -1
  end
end

class Silver < Coin; end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)

COINS = [mk(0), mk(1)]
p COINS.max.w
p COINS[1].w

class Bead
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = w <=> o.w
end

class Glass < Bead
  def <=>(o)
    $glass = true
    20.times { BEADS << bead(5) } if BEADS.size < 22
    0
  end
end

class Wood < Bead; end

#: (Integer) -> Bead
def bead(i) = i.even? ? Glass.new(i) : Wood.new(i)

$glass = false
BEADS = [bead(0), bead(1)]
BEADS.sort!
p $glass
p BEADS.size
p BEADS.map(&:w).sort

class Tile
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = w <=> o.w
end

class Clay < Tile
  def <=>(o)
    $clay = true
    TILES.clear
    0
  end
end

class Slate < Tile; end

#: (Integer) -> Tile
def tile(i) = i.even? ? Clay.new(i) : Slate.new(i)

$clay = false
TILES = [tile(0), tile(1), tile(3)]
TILES.sort!
p $clay
p TILES.size
p TILES.map(&:w).sort
