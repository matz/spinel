# find and rfind with a block and a boxed ifnone (the arm of a rest's
# splat, or one read out of a mixed value): asked only when nothing matched,
# nil answering nil.

def k(t, *a, &b) = t.rfind(*a, &b)
p k([1, 2, 3]) { |x| x < 3 }
p k([1, 2, 3], -> { 9 }) { |x| x > 5 }
p k([1, 2, 3], -> { 9 }) { |x| x > 1 }

def f(t, *a, &b) = t.find(*a, &b)
p f([1, 2, 3]) { |x| x > 1 }
p f([1, 2, 3], proc { :none }) { |x| x > 5 }

x = [nil, -> { 9 }, 7]
p [1, 2, 3].find(x[1]) { |v| v > 5 }
p [1, 2, 3].find(x[0]) { |v| v > 5 }
p [1, 2, 3].rfind(x[1]) { |v| v < 3 }
p [1, 2, 3].rfind(x[1]) { |v| v > 3 }
p ["a", "b"].rfind(x[1]) { |v| v == "c" }
