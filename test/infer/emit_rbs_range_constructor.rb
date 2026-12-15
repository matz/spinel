# The constructor follows the readers. The last element and both
# extrema can expose a Float end, but last(n) selects Integer elements.
def endpoint(r) = r.last
def tail(r) = r.last(1)
def extrema(r) = r.minmax
def measured(r) = r.size

p endpoint(1..3)
p tail(1..3)
p extrema(1..3)
p measured(Range.new(1, 2.5))
