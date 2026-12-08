# a class method's `self.name` handed to a call that method_missing splits: the split points the call's children at the nodes it
# makes, and the climb from the self call to its def crosses one of them
class Bar
  def method_missing(n, *a) = [:bar, n, a]
  def respond_to_missing?(n, p = false) = true
end
class Foo
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(n, p = false) = true
  def self.go
    x = [Foo.new, Bar.new].first
    y = [Bar.new, Foo.new].first
    [x.a1(self.name), y.a2(1), x.a3(2, self.name)]
  end
end
p Foo.go
