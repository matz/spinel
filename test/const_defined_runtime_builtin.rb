class Foo
  X = 1
  def self.has?(n) = const_defined?(n)
end
names = ["X", "String", "Comparable", "Y"]
p names.map { |n| Foo.has?(n) }
