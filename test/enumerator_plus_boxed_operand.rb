# Enumerator#+ where either side is held with other types (here nil on a
# branch that never runs): the chain of the two.
a = [1, 2].each
b = [3].each
c = a + b
p c.is_a?(Enumerator::Chain), c.to_a, c.class
b = nil if ARGV.size > 99
e = [[1].each, 1].first
p (e + [2, 3]).to_a, (e + (4..5)).map { |x| x * 2 }
