# A collector's Enumerator in a boxed slot (`(1; r.enum_for(:find_all))`)
# whose each takes a Symbol's block or a `|*a|` block: the collector calls
# it with each item, which the block takes as its arguments, where the
# block read the item as the Array of them and the run faulted.
e = (1; (1..4).enum_for(:find_all))
p e.each(&:even?)
p e.each { |*a| a[0].odd? }
m = (1; (1..3).enum_for(:map))
p m.each { |*a| a }
p m.each(&:succ)
