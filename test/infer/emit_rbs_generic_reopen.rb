# --emit-rbs writes a reopened generic core class with the type parameters
# the core declares it with: RBS refuses `class Array` without them.
class Array
  def second = self[1]
end
class Hash
  def size_twice = size * 2
end
class Range
  def span = self.end - self.begin
end
p [1, 2].second
p({ a: 1 }.size_twice)
p (1..4).span
