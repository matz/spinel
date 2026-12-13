# The same call can reach an override and an inherited builtin. The
# block goes to the override but Array#first leaves it unused.
class Bundle
  def first = yield
  def slice(key) = key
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
