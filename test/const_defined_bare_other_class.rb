class Foo
  def self.b = const_defined?(:LATE)
end
class Other
  LATE = 2
end
p Foo.b
