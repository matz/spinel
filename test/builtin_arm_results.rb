# The same call can reach an override and an inherited builtin. The
# block goes to the override but Array#first leaves it unused.
class Bundle
  def first = yield
  def slice(key) = key
  def key(n) = n
end

def read(xs)
  xs.first { :custom }
end

def part(xs)
  xs.slice(:a)
end

p read([3, 5])
p read(Bundle.new)
p part({a: 7, b: 8})
p part(Bundle.new)

# A concrete Hash face has its own outer ask for this nested argument.
def lookup(xs)
  xs.key(1 + 2 + 3 + 4 + 5 + 6 + 7 + 8 + 9 + 10 + 11 + 12)
end
p lookup({hit: 78})
p lookup(Bundle.new)
