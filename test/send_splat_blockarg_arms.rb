# `__send__(m, *a, &b)` -- a delegator's method_missing -- over an Array:
# the splat's per-size arms reset the dispatch's arm and dropped the name it
# is found by, so the dispatch had no case at all; and `max(*a, &b)` read
# the splat as max(n), reversing a bare max's Integer
def f(m, *a, &b) = [3, 1, 2].__send__(m, *a, &b)
p f(:max)
p f(:max, 2)
p f(:first, 2)
p f(:sum)
p f(:map) { |x| x * 2 }

def g(*a, &b) = [3, 1, 2].max(*a, &b)
p g
p g(2)
p g { |x, y| y <=> x }
p g(2) { |x, y| y <=> x }
def n(*a, &b) = [3, 1, 2].min(*a, &b)
p n
p n(2) { |x, y| y <=> x }
