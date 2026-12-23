# A Range whose end is an Integer that may be nil, from a parameter or a
# local: whether the program makes an endless one is known only once those
# are marked nilable, after the size and count calls were typed

def size_of(x) = x.size
def count_of(x) = x.count
def from(a, b) = a..b

p size_of([1, 2])
p size_of(from(1, 3))
p size_of(from(1, nil))
p count_of({ a: 1 })
p count_of(from(2, nil))

b = ARGV.size > 5 ? 3 : nil
p size_of(1..b)
p size_of(1..4)
