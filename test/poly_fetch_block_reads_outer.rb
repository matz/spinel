# A Hash's fetch, or an Array's sum, beside a program class's method of the
# same name that takes no block: the dispatch hands the builtin the block as
# a proc, and a block that reads an outer variable keeps it.
class S
  def fetch(k) = k
  def sum(init) = [:s, init]
end

def pick(o) = o.fetch(:a) { o.fetch(:b) }
def miss(o, d)
  o.fetch(:z) { |k| [k, d] }
end
def total(o)
  q = 7
  o.sum(0) { |x| x + q }
end

p pick([{a: 1}, S.new][ARGV.size])
p pick([S.new, {a: 1}][ARGV.size])
p miss([{a: 1}, S.new][ARGV.size], 5)
p miss([S.new, {a: 1}][ARGV.size], 5)
p total([[1, 2], S.new][ARGV.size])
p total([S.new, [1, 2]][ARGV.size])
