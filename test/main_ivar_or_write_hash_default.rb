# `@h ||= Hash.new(default)` in main's own instance variable: the Hash takes its kind from the later stores.
def counts
  @counts ||= Hash.new(0)
  @counts[1] += 1
  @counts
end
counts
p counts, counts[9]

def names
  @names ||= Hash.new("none")
  @names[:a] = "x"
  @names
end
p names, names[:b]

@top ||= Hash.new(1.5)
@top["k"] += 1
p @top, @top["z"]

@kept = { 1 => 2 }
@kept &&= Hash.new(0)
@kept[3] += 4
p @kept

# The default is a value of the Hash in a class too, of another kind than the values stored.
class Shop
  def prices
    @prices ||= Hash.new(1.5)
    @prices["k"] = 1
    @prices
  end

  def notes
    @notes = { "a" => 1 }
    @notes &&= Hash.new("none")
    @notes["n"] = 3
    @notes
  end
end
shop = Shop.new
p shop.prices, shop.prices["z"]
p shop.notes, shop.notes["z"]

# a default that does not fit, with `capacity:`, where the `&&=` does not run
class Later
  def reset = @map &&= Hash.new("none", capacity: 8)
  def add
    @map ||= {}
    @map["a"] = 7
    @map
  end
end
later = Later.new
p later.reset, later.add
