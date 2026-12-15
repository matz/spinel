# --emit-rbs writes a value that may be nil as `T?`, as --emit-types'
# return_nullable says, and the read-back keeps the nil.
def find(a, x) = a.index(x)
def name_at(a, i) = a[i]
def size_of(a) = a.size
p find([1, 2, 3], 9)
p find([1, 2, 3], 2)
p name_at(["a"], 3)
p name_at(["a"], 0)
p size_of([1])
def label(x = nil, k: nil) = "#{x.inspect} #{k.inspect}"
p label
p label(1, k: 2)
