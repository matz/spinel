# Before the reopening's <=> is defined, an Array compares with an object
# through its #to_ary, as CRuby's Array#<=> does; one without it does not.
class W; def to_ary = [5]; end
class Bad; def to_ary = 3; end
a = [[1], 1].first
w = [W.new, 1].first
p((Range.new(a, w).class rescue $!.class))
p((Range.new(a, [Object.new, 1].first) rescue $!.class))
p((Range.new(a, [Bad.new, 1].first) rescue $!.class))
class Array; def <=>(o) = nil; end
