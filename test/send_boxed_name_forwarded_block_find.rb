# __send__ with a name read out of a mixed Hash and a forwarded block:
# the find arm tests the forwarded block's boxed value by truth rules.
def s(o, m, *a, &b) = o.__send__({ k: m, j: 2.5 }[:k], *a, &b)
p s([3, 1], :push, 4)
p s([3, 1, 5], :find) { |x| x > 2 && x < 5 }
p s([3, 1, 5], :detect) { |x| x == 5 ? :five : nil }
p s([0, 1], :find) { |x| x }
p s([3, 1], :find) { |x| nil }
p s([3, 1, 5], :select) { |x| x.odd? && x > 1 }
p [4, 0, 7].find { |x| x }
