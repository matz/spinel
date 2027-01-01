# to_i with an argument, on a value whose class is not known: NoMethodError where the class has no to_i, else the error
# of the count. A Symbol's block over a splat makes the same call.
def t = (p yield) rescue puts("#{$!.class}: #{$!.message}")
def go(*a) = yield(*a)
class Plain; end
class Own; def to_i = 4; end
[[1, 2], { a: 1 }, "7", 5, 2.5, nil, :a, true, 1..2, 2**3, 3r, 2i, Plain.new, Own.new, Plain].each do |x|
  t { x.to_i(8) }
  t { go(x, 8, &:to_i) }
end
t { go([1, 2], 1, 2, &:to_i) }
t { go([1, 2], 1, &:to_f) }
