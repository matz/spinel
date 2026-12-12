# An include or prepend in a reopening (or through `K.include`) joins the
# ancestors when it runs: ancestors, is_a?, ===, include? and < answer as
# method lookup does before it.
module Loud; def hi = "loud " + super; end
module Quiet; def lo = "q"; end
class Kid; def hi = "kid"; end
class Sub < Kid; end
k = Kid.new
s = Sub.new
p Kid.ancestors.first(3), Sub.ancestors.first(3)
p k.is_a?(Loud), k.kind_of?(Loud), Loud === k, s.is_a?(Loud)
p Kid.include?(Loud), Kid < Loud, Kid <= Loud, Kid.include?(Quiet), k.is_a?(Quiet)
p(case k when Loud then :loud else :plain end)
p k.hi
class Kid; prepend Loud; include Quiet; end
p Kid.ancestors.first(3), Sub.ancestors.first(3)
p k.is_a?(Loud), k.kind_of?(Loud), Loud === k, s.is_a?(Loud)
p Kid.include?(Loud), Kid < Loud, Kid <= Loud, Kid.include?(Quiet), k.is_a?(Quiet)
p(case k when Loud then :loud else :plain end)
p k.hi, k.lo

module A; end
module C; end
module D; end
class K; include A; end
p K.include?(C), K.new.is_a?(C)
K.include(C)
p K.ancestors.first(3), K.include?(C), K.new.is_a?(C)
p C.include?(D), K.include?(D)
module C; include D; end
p C.include?(D), K.include?(D), C.ancestors
