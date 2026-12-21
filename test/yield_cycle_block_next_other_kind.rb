# yield.cycle where the block answers an Array or, by next, a Range: the
# Enumerator cycles whichever value the block gave.
def w = p(yield.cycle.first(3))
w { next 1..2 if ARGV.size == 99; ["x", "y"] }
w { next 1..2 if ARGV.empty?; ["x", "y"] }
w { [3, 4] }
