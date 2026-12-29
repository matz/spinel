# ARGF is Enumerable, so a chain takes it. Its lines are read as the chain is
# walked: making the chain reads none, and first(1) reads one.
c = Enumerator::Chain.new(ARGF, [1])
p ARGF.gets
p c.first(1)
p ARGF.gets
p Enumerator::Chain.new([ARGF, nil][ARGV.size], [2]).to_a
p c.to_a
