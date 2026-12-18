# divide with a two-parameter block asks the block about each unordered pair
# of members once in each direction, members before themselves never, and
# the second direction only when the first held, as CRuby's does; two
# members that hold both ways are in one subset. Without a block it answers
# an Enumerator, whose block's arity picks the form. The subsets of an
# identity Set compare by identity.
require "set"
pairs = []
p Set[1, 2, 3].divide { |x, y| pairs << [x, y]; (x - y).abs == 1 }
p pairs
calls = []
p Set[1, 2].divide { |x, y| calls << [x, y]; x < y }
p calls
p Set[1, 2].divide { |x, y| false }
p Set[3].divide { |x, y| raise "never asked" }
p Set[].divide { |x, y| raise "never asked" }
p Set[1, 2, 3, 4].divide.class
p Set[1, 2, 3, 4].divide.each { |a, b| (a + b).even? }
p Set[1, 2, 3, 4].divide.each { |a| a.odd? }
p Set[1, 2, 3, 4].divide { |a| a.odd? }
s = Set["a", "b"].compare_by_identity
d = s.divide { |x, y| true }
p d.first.compare_by_identity?, d.compare_by_identity?
