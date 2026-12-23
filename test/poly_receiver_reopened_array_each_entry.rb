# A block-carrying each_entry or each on a value of no settled type (an
# Array at one call, an Enumerator at another) runs the program's reopen
# of Array for an Array, and the builtin for anything else.
class Array
  def each_entry
    self << "s"
  end
end

def add(list) = list.each_entry { |x| x }
xs = []
add(xs)
r = add([1, 2].each)
p r.class
p xs

class Hash
  def each
    yield :own
    self
  end
end

def walk(v) = v.each { |x| p x }
walk({a: 1})
walk([1, 2].each)
walk([3])
