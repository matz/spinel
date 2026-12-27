# spinel: reject-unsupported: a lazy with_index offset that is a Float (CRuby pairs the first element with it as it is)
# CRuby gives [[1, 2.7], [2, 3]]: the first index is the offset itself, and
# the fused loop's index is an Integer.
p (1..10).lazy.with_index(2.7).first(2)
