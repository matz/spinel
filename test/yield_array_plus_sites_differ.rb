# `yield + [x]` where the blocks at the call sites answer Arrays of
# different kinds: each site's concatenation is boxed into the result.
def k
  yield + [0]
end
p k { [1.0] }
p k { [1, 2.0] }
p k { [1] }
p k { ["a"] }

def stable_sort_by(items)
  items.each_with_index.sort_by { |x, i| yield(x) + [i] }.map(&:first)
end
p stable_sort_by(%w[bb a cc d]) { |s| [s.size] }
p stable_sort_by([3, 1, 2]) { |n| [n.to_f] }
