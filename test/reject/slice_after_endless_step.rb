# A run grouping with a block over an endless step lists the sequence before it groups, so it never ends: the compiler refuses it. (CRuby prints [[1, 3], [5, 7, 9]].)
p (1..).step(2).slice_after { |x| x % 3 == 0 }.first(2)
