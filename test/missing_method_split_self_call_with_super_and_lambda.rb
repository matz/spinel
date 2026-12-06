# a class method's `super(z)` and a lambda's `self.name` handed to calls that method_missing splits: the climb from the self call to its def crosses nodes the split made
class Bar
  def method_missing(n, *a, &b) = [:bar, n, a, b ? b.call(1) : nil]
  def respond_to_missing?(n, p = false) = true
end
class Base
  def self.go(z) = [:base, z]
  def method_missing(n, *a) = [:base_mm, n, a]
  def respond_to_missing?(n, p = false) = true
end
class Foo < Base
  def method_missing(n, *a) = [:foo, n, super]
  def self.go(z)
    x = [Foo.new, Bar.new].first
    [x.a1(super(z), self.name), x.a2(lambda { self.name }.call)]
  end
end
p Foo.go(5)
