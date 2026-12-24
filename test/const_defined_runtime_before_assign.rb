class Foo
  def self.has?(n) = const_defined?(n)
end
n = ["LATE"].first
p Foo.has?(n)
class Foo
  LATE = 1
end
p Foo.has?(n)
