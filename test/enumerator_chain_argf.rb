# ARGF is Enumerable, so a chain takes it: the lines left in its input
p ARGF.gets
p Enumerator::Chain.new(ARGF, [1]).to_a
p Enumerator::Chain.new([ARGF, nil][ARGV.size], [2]).to_a
