# A chain of seven methods each passing the call on with or without a block,
# one link also called with a String (in code that never runs): the inlined
# chain answers a boxed Array where the site's slot is the Integer array, and
# the conversion stands. The converted value was dropped for the slot's nil.
def c0(n) = block_given? ? c1(n) { |i| yield i } : c1(n)
def c1(n) = block_given? ? c2(n) { |i| yield i } : c2(n)
def c2(n) = block_given? ? c3(n) { |i| yield i } : c3(n)
def c3(n) = block_given? ? c4(n) { |i| yield i } : c4(n)
def c4(n) = block_given? ? c5(n) { |i| yield i } : c5(n)
def c5(n) = block_given? ? c6(n) { |i| yield i } : c6(n)
def c6(n) = block_given? ? [yield(n)] : [n]
c1("s") if ARGV.size > 99
p c0(2)
p c0(3) { |i| i * 10 }
