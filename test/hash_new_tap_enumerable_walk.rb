# A Hash made by Hash.new that no store types (filled through a tap's block
# parameter, or left empty) is a boxed value: an Enumerable walk with a block
# on it runs through the runtime walk. It was a NoMethodError naming the
# walk, or its answer was read as nil.
h = Hash.new(0).tap { |t| %w[a b a].each { |w| t[w] += 1 } }
p h
p h.min_by { |k, v| v }
p h.min_by { |kv| kv[1] }
p h.max_by { |k, v| v }
p h.sort_by { |k, v| v }
p h.map { |k, v| v }
p h.select { |k, v| v > 1 }
p h.count { |k, v| v > 0 }
p h.find { |k, v| v == 1 }
g = Hash.new(0).tap { |t| t["a"] += 1 }
p g["x"], g
p g.min_by { |k, v| v }
e = Hash.new(0)
p e.min_by { |k, v| v }
f = Hash.new.tap { }
f.store("b", 1)
p f
