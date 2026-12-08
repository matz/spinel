# Local copies (`copy = h`) of Hash locals widened by nullable literals or
# widened method returns must widen alongside their source local, while a copy
# destination with other writes stays narrow so types remain consistent.
def ni(x)
  x == 0 ? nil : x
end

def make_lit_hash(x)
  { 1 => ni(x), 2 => ni(5) }
end

def make_store_hash(xs)
  seen = {}
  xs.each_with_index { |x, i| seen[ni(x)] = i }
  seen
end

# Hash literal local + copy + block iteration
h1 = { 1 => ni(0), 2 => ni(5) }
c1 = h1
p [c1[1], c1[2]]
c1.each { |k, v| p [k, v] }

# Widened method return local + copy + block iteration
h2 = make_lit_hash(0)
c2 = h2
p [c2[1], c2[2]]
c2.each { |k, v| p [k, v] }

# Store-widened method return local + copy + block iteration
h3 = make_store_hash([0, 3])
c3 = h3
p [c3[nil], c3[3]]
c3.each { |k, v| p [k, v] }

# Copy local that also receives a distinct Hash stays consistent (no widen)
h4 = { 1 => ni(1) }
c4 = { 2 => 3 }
c4 = h4
p c4[1]
