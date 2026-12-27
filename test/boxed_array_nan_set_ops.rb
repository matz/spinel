# A boxed Float Array finds the same NaN in uniq and the set operations, as
# a typed one does, and its <=> with a NaN answers nil.
nan = Float::NAN
fa = [[1.0, nan, 2.0], nil][0]
p((fa + [nan]).uniq)
p fa - [nan], fa & [nan], fa | [nan]
p fa.intersection([nan]), fa.intersect?([nan]), fa.union([nan]).size
p fa.difference([nan])
p fa <=> fa.dup, fa <=> [1.0, nan, 2.0]
p fa == fa.dup, fa.eql?(fa.dup)
