# The same method forwards a collision block to a boxed receiver.
# Its key and both values are boxed, including inside the typed map!.
def combine(left, right, &block)
  left.merge(right, &block)
end

values = [1, 2]
left = [{ a: 10 }, [0]][ARGV.size]
p values.map! { |x|
  row = combine(left, { a: 3 }) { |key, old, fresh| old + fresh + x }
  row[:a]
}
p values
words = ["hi", "bye"]
p words.collect! { |x| x.upcase }
p left.merge({ a: 2 }) { |key, old, fresh| [key, old, fresh] }
p left
