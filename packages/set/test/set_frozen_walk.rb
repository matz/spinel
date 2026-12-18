# A frozen Set is walked like any other, freezing it inside the walk is
# allowed, and a copy taken afterwards is not under the walk. map! and
# collect! under a walk raise CRuby's RuntimeError, after the block has seen
# every member and the mapped values are hashed: an error from a mapped
# value's hash comes first, as in CRuby.
def try(label)
  puts "#{label}: #{yield.inspect}"
rescue FrozenError, RuntimeError, ArgumentError => e
  puts "#{label}: #{e.class}: #{e.message}"
end
try("frozen each") { out = []; Set[1, 2].freeze.each { |x| out << x }; out }
try("frozen each returns self") { s = Set[1].freeze; s.each { |x| x }.equal?(s) }
try("frozen each_with_index") { Set[3, 4].freeze.each_with_index.to_a }
try("freeze inside each") { s = Set[1, 2]; out = []; s.each { |x| out << x; s.freeze }; [out, s.frozen?] }
try("freeze inside each then clone adds") { s = Set[1]; s.each { s.freeze }; s.clone(freeze: false).add(2).to_a }
try("frozen then dup adds") { s = Set[1].freeze; s.dup.add(2).to_a }
try("map! under each") { s = Set[:a]; seen = []; s.each { s.map! { |v| seen << v; :b } }; [seen, s.to_a] }
try("collect! under each") { s = Set[1, 2]; n = 0; s.each { n += 1; s.collect! { |v| v + 10 } }; n }
class BadHash; def hash = raise(ArgumentError, "no hash"); end
try("map! under each, hash raises") { s = Set[1]; s.each { s.map! { BadHash.new } }; s.to_a }
try("map! after each") { s = Set[1, 2]; s.each { |x| x }; s.map! { |v| v * 2 }.to_a }
try("map! on frozen") { Set[1].freeze.map! { |v| v } }
try("add under frozen each") { s = Set[1].freeze; s.each { s.add(2) } }
