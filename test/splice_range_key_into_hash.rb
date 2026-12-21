# A range key into a Hash is a key like any other, the value stored whole,
# whether the range's ends are typed or read out of a boxed value, into a
# Hash, a Hash subclass, or a parameter given both an Array and a Hash.

# A Hash takes a range key whole, ends typed or not, the value unspliced
def put_whole(h, s)
  h[s["a"]..s["b"]] = ["x"]
end
seeded = {"seed" => 1}
put_whole(seeded, {"a" => 0, "b" => 1, "note" => "n"})
p seeded
def put_lit(h)
  h[0..1] = ["y"]
end
lit = {"seed" => 1}
put_lit(lit)
p lit

# and so does a parameter given both an Array and a Hash
def put_either(c, s)
  c[s["a"]..s["b"]] = ["z"]
end
either = %w[p q r].first(2)
put_either(either, {"a" => 0, "b" => 1, "note" => "n"})
keyed = {(0..1) => "old"}
put_either(keyed, {"a" => 0, "b" => 1, "note" => "n"})
p either, keyed, keyed[0..1]

# a Hash subclass's too
class KeyedTable < Hash; end
kt = KeyedTable.new
kt["seed"] = 1
kt[{"a" => 0, "b" => 1, "note" => "n"}["a"]..{"a" => 0, "b" => 1, "note" => "n"}["b"]] = ["w"]
p kt

# an empty value: the Array loses the range, the Hash keeps []
def put_empty(c, s)
  c[s["a"]..s["b"]] = []
end
trimmed = %w[p q r].first(3)
put_empty(trimmed, {"a" => 0, "b" => 1, "note" => "n"})
blank = {"seed" => 1}
put_empty(blank, {"a" => 0, "b" => 1, "note" => "n"})
p trimmed, blank

# and a parameter given both an Array and a Hash subclass's object
def put_mixed(c, s)
  c[s["a"]..s["b"]] = ["v"]
end
table = KeyedTable.new
table["seed"] = 1
put_mixed(table, {"a" => 0, "b" => 1, "note" => "n"})
row = %w[p q r].first(3)
put_mixed(row, {"a" => 0, "b" => 1, "note" => "n"})
p table, row
