# to_i(base) where the program gives Object a to_i, which each value then has.
class Object; def to_i = 77; end
def t = (p yield) rescue puts("#{$!.class}: #{$!.message}")
[[1, 2], :a, true, nil, 5, "7"].each { |x| t { x.to_i(16) } }
