# Blocks of other shapes on receivers whose type is known: a fold whose
# block answers a value of another kind than its seed, an Enumerator's uniq
# by `&:m` or `|*v|`, Hash#fetch and #delete with `|*v|`, a local given
# Procs of two arities handed to Hash#each and #map, and a Symbol held in a
# top-level instance variable made a Proc.
p [1, 2].reduce(0) { |a, b| b > 1 }
p [1, 2].inject(1.5) { |a, b| :s }
p [1, 2].reduce(0) { |a, b| b.to_s }
p [1, 2].reduce(1) { |a, b| [a, b] }
p (1..3).reduce(1) { |*v| v }
p (1..3).inject(0) { |a, (b, c)| [a, b, c] }
p %w[a b].reduce("") { |a, b| a.to_s.size }
p [1, 2].reduce(0) { |a, b| a + b }

e = [1, 2, 3, 4].each
p e.uniq(&:odd?)
p e.uniq { |*v| v[0].odd? }
p e.uniq { |v| v.odd? }

h = {a: 1, b: 2}
p h.fetch(:z) { |*v| v }
p h.delete(:z) { |*v| v }
p h.fetch(:a) { |*v| v }
s = {"a" => 1}
p s.fetch("q") { |*v| v }
p s.delete("q") { |*v| v }

pr = proc { |k, v| print k, v, " " }
h.each(&pr)
pr = proc { |kv| print kv.inspect, " " }
h.each(&pr)
p h.map(&pr)

@sym = :upcase
p @sym.to_proc.call("ab")
p %w[a b].map(&@sym)
