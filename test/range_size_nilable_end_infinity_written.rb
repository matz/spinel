# As range_size_nilable_end_infinity, in a program that also writes an
# endless Range out: the question is yes before the nilable marks, and the
# calls typed under it answer Infinity already

def size_of(x) = x.size
def count_of(x) = x.count
def from(a, b) = a..b
lit = 1..nil
p size_of([1, 2])
p size_of(from(1, nil))
p count_of(from(2, nil))
b = ARGV.size > 5 ? 3 : nil
p size_of(1..b)
p size_of(lit)
p size_of(1..4)
