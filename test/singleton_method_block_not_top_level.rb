# A block given to one object's define_singleton_method that reads a local of
# the method around it makes no method of the top level: neither a bare call
# nor respond_to? finds it, and a top-level method of the name is its own.
class A
  def hi = 1
end

def one
  a = A.new
  k = 5
  a.define_singleton_method(:foo) { |b| [b, k] }
end

def two
  a = A.new
  k = []
  a.define_singleton_method(:foo) { |b| k << b }
end

def three
  a = A.new
  k = 5
  a.define_singleton_method(:bar) { |b| [b, k] }
end

def foo(x) = "main #{x}"

p foo(5)
p respond_to?(:foo, true)
p respond_to?(:bar, true)
begin
  bar(1)
rescue NoMethodError => e
  puts e.class
end
p A.new.hi
