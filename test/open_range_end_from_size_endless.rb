# As open_range_end_from_size, in a program that does make an endless Range,
# after the one whose end asks: size and count still answer Infinity

def upto_last(x, flag)
  r = 0..(flag ? x.size - 1 : 5)
  r.to_a
end
p upto_last([1, 2, 3], true)
p upto_last(1..4, true)

def size_of(x) = x.size
def count_of(x) = x.count
open = 1..nil
p upto_last(open, false)
p size_of([1, 2])
p size_of(1..3)
p size_of(open)
p count_of([1])
p count_of(open)
