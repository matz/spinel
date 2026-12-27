# The class-value split gives `c.delete(n)` a File.delete arm for a store that
# may be the File class, built from copies of the call: the call as written,
# and its arguments, are left outside the tree. The read of n there never
# runs, so n, written on the line before, is no nil (no "may be unset").
#: (Hash[String, Integer]) -> Integer
def apply(counters) = counters.sum { |_, v| v }

def go(attr, by, store)
  n = attr.to_s
  h = { n => by }
  t = apply(h)
  c = store
  c.delete(n) if c
  t
end

p go(:a, 1, nil)
p go(:a, 2, ["a", "b"])
p go(:a, 3, ARGV.size > 99 ? File : { "a" => 1 })
