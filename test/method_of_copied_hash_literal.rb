# A Method of a Hash literal given as a block, which stores a key or a value of another kind than the literal's.
["y"].each_with_index(&{ "k" => 1 }.method(:store))
["y"].each_with_index(&{ "k" => 1 }.method(:[]=))
["y"].each_with_index(&({ "k" => 1 }).method(:store))
p ["y"].each_with_index.map(&{ "k" => 1 }.method(:store))

def go(xs) = xs.each_with_index(&{ "k" => 1 }.method(:store))
p go(["y"]), go(["z", "w"])

# the Hash the block's Method stored into
["y"].each_with_index(&(h = { "k" => 1 }).method(:store))
p h
seen = nil
[["y", 5], ["k", 6]].each { |k, v| [k].each_with_index(&(seen = { "k" => 1 }).method(:store)) }
p seen
m = { "k" => 1 }.method(:store)
["y"].each_with_index(&m)
p m.receiver

# one that only reads
p ["k", "y"].map(&{ "k" => 1 }.method(:[])), ["k", "y"].map(&{ "k" => 1 }.method(:key?))
