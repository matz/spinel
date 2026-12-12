# A subclass's <=> that writes the Array it compares, on an Array whose
# elements are typed as a base class: max answers the element it compared,
# and sort! leaves the sorted copy, whatever the <=> wrote meanwhile (as
# CRuby). The copy's length bounds what sort! reads back.
class Coin
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = w <=> o.w
end

class Gold < Coin; end

class Silver < Coin
  def <=>(o)
    COINS[1] = mk(99)
    1
  end
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new(i) : Silver.new(i)

COINS = [mk(0), mk(1)]
p COINS.max.w

class Bead
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = w <=> o.w
end

class Glass < Bead
  def <=>(o)
    20.times { BEADS << bead(5) } if BEADS.size < 22
    0
  end
end

class Wood < Bead; end

#: (Integer) -> Bead
def bead(i) = i.even? ? Glass.new(i) : Wood.new(i)

BEADS = [bead(0), bead(1)]
BEADS.sort!
p BEADS.size
p BEADS.map(&:w).sort

class Tile
  attr_reader :w
  def initialize(w) = @w = w
  def <=>(o) = w <=> o.w
end

class Clay < Tile
  def <=>(o)
    TILES.clear
    0
  end
end

class Slate < Tile; end

#: (Integer) -> Tile
def tile(i) = i.even? ? Clay.new(i) : Slate.new(i)

TILES = [tile(0), tile(1), tile(3)]
TILES.sort!
p TILES.size
p TILES.map(&:w).sort
