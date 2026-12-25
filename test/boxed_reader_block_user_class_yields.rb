# A block given to a reader Array leaves unused (first, size, include?)
# on a value that is an Array at one call and an object of the program's
# whose method of that name yields at another: the object's method gets it.
def id(v) = v
class Bundle
  def first = yield
  def size(&b) = b ? b.call : 0
end
def read(xs) = xs.first { :custom }
def count(xs) = xs.size { 9 }
p read([3, 5])
p read(id(Bundle).new)
p count([1, 2])
p count(id(Bundle).new)
p [7].first { :never }
