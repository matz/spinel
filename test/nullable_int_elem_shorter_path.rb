# Shorter path re-explores a shared memoized call node that first hit the depth
# cap on a longer path: the `then` arm reaches `mid`'s `leaf` call at depth 8
# (caching a capped false when `Array.new` sits at depth 9 > 8), and the `else`
# arm reaches the same `leaf` call at depth 2 and marks `a` as holding nullable
# Integer elements so the proved-in-bounds loop reads `nil` rather than raw 0.
def leaf
  Array.new(2) { |i| i == 0 ? 1 : nil }
end

def mid = leaf
def c1 = mid
def c2 = c1
def c3 = c2
def c4 = c3
def c5 = c4
def c6 = c5

a = ARGV.size == 99 ? c6 : mid
i = 0
while i < a.size
  p a[i]
  i += 1
end
