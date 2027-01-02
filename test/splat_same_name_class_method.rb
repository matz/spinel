# A splat handed on by a class method to a builtin of its own name, of a class that is nowhere a value
class A
  include Enumerable
  def each
    yield 3
    yield 1
    self
  end
end
class B
  include Enumerable
  def each
    yield 5
    yield 4
    self
  end
end
class T
  def self.to_a(e, *a) = e.to_a(*a)
  def self.minmax(e, *a) = e.minmax(*a)
  def self.uniq(e, *a) = e.uniq(*a)
  def self.sort(e, *a) = e.sort(*a)
end
[A.new, B.new, [2, 1]].each { |e| p T.to_a(e), T.minmax(e), T.uniq(e), T.sort(e) }
