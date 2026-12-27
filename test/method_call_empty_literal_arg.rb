# An empty [] or {} given to a Method whose target is not in sight.
def zipper(x) = x.method(:zip)
p zipper([1, 2]).call([])
p zipper([1, 2]).call({})
def memo(x) = x.method(:each_with_object)
p memo([1, 2]).call([]).to_a
def size_of(a) = a.size
def sizer = method(:size_of)
p sizer.call([]), sizer.call({})
def join(a, b) = a + [b]
h = { join: method(:join) }
p h[:join].call([], 3)
