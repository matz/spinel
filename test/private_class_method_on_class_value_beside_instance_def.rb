# A private or protected class method called on a value that holds one of
# several classes raises NoMethodError, also when another class of the
# program has an instance method of the same name.

class C
  def self.foo = 1
  private_class_method :foo
  def self.bar = 2
  def self.baz = 3
  class << self
    protected :baz
  end
  def self.mine = foo + 10
end
class D
  def self.foo = 4
  def self.bar = 5
  def self.baz = 6
end

[C, D].each do |k|
  begin
    p k.foo
  rescue NoMethodError => e
    p e.message
  end
  p k.bar
  begin
    p k.baz
  rescue NoMethodError => e
    p e.message
  end
end
p C.mine
p C.send(:foo)

class Other
  def foo = :other
  def baz = :other
end
p Other.new.foo
