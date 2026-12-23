# A Module word replaced by a `...` method whose super runs under a
# condition: the NoMethodError's args keep the keywords as one Hash.
class Module
  def private_class_method(...) = (super if ARGV.empty?)
  def public_class_method(...)
    x = 1
    super if x == 1
  end
end
class C
  def self.m = 1
end
begin
  C.private_class_method(flag: 7)
rescue NoMethodError => e
  p e.class, e.args
end
begin
  C.private_class_method(:m, 3, k: 2)
rescue NoMethodError => e
  p e.args
end
begin
  C.public_class_method(:m)
rescue NoMethodError => e
  p e.args
end
p C.m
