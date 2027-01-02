# A method forwards its own block twice: first to a run grouping, whose
# Enumerator runs the block after the method returns (the forward stays a
# value, blk.call), then to map, where it may become a yield.
def pieces(a, &blk)
  e = a.slice_when(&blk)
  m = a.map(&blk)
  [e.to_a, m]
end
p pieces([1, 2, 4, 5, 7]) { |*xs| xs.sum.odd? }
p pieces([3, 3, 8]) { |*xs| xs.size > 1 }

def runs(a, &blk)
  c = a.chunk_while(&blk)
  s = a.select(&blk)
  [s, c.to_a]
end
p runs([1, 2, 2, 3]) { |*xs| xs.first.even? }

def later(a, &blk)
  m = a.map(&blk)
  e = a.slice_when(&blk)
  [m, e.to_a]
end
p later([1, 1, 2]) { |*xs| xs.sum > 2 }
