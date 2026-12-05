# A program Hash#min that yields one value keeps the forwarded block as it
# is: the block sees that one value, not two entries.
class Hash
  def min = yield(first)
end
def f(h, &b) = h.min(&b)
p f({ a: 3, b: 1 }) { |x, *rest| [x, rest] }
p f({ a: 3, b: 1 }) { |x, y| [x, y] }
