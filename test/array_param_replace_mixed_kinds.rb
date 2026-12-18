# A helper replacing its parameter's contents with an Array of several
# kinds: the caller's Array holds them all, as with concat.
def swap(list) = list.replace([2, "s"])
def swap_with(list, other) = list.replace(other)
def add(list) = list << 1

xs = [1]
swap(xs)
p xs

ys = []
add(ys)
swap(ys)
p ys

zs = [1]
swap_with(zs, [2, :s])
p zs
