# A conflict's result is stored, even when the block answers nil.
h = {1 => 1, 2 => 2}
p h.merge!({1 => 3, 3 => 4}) {}
p h.key?(1), h[1], h.values

s = {"a" => 1, "b" => 2}
p s.update({"a" => 5, "b" => 6}) { |key, old, val|
  next nil if key == "a"
  old + val
}
p s.fetch("a"), s.key?("a")
