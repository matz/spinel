# The inner iteration must leave both the outer parameter and its
# expression types intact for the rest of the block.
def windows(values)
  values.each_slice(2) do |slice|
    p slice.map { |value| value.to_s }
    "a b".split.each { |word| p [word, slice.first] }
    p slice.last
  end
end
windows([1, 2, 3])
windows(["one", "two"])

def pair_keys(values)
  p values.map(&:first)
  p values.map { |pair| pair.last }
end
pair_keys([[1, 2], [3, 4]])
pair_keys({ a: 10, b: 20 })
