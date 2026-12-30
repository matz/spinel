# the methods of Object called with no receiver in a method, as on self
class D
  def initialize = @v = 1
  def a = hash == self.hash
  def b = hash().class
  def c = singleton_methods
  def d = yield_self { |x| x.class }
  def e = yield_self.class
  def f = [object_id.class, itself.equal?(self), instance_variables, frozen?, nil?, methods.include?(:a)]
  def g = eql?(self) && equal?(self) && is_a?(D) && respond_to?(:a)
  def key(cache) = cache[hash] ||= 5
end
d = D.new
def d.one = 1
p d.a, d.b, d.c, d.d, d.e, d.f, d.g, d.key({})
p hash.class, hash == self.hash
class M < BasicObject
  def method_missing(name, *args) = [name, args]
  def a = hash
end
p M.new.a
class U
  undef hash
  def a = hash
end
begin
  U.new.a
rescue NameError => e
  p e.class, e.name
end
class Own
  def hash = 5
  def key = hash
  def otherwise = missing_name
end
p Own.new.key
begin
  Own.new.otherwise
rescue NameError => e
  p e.class, e.name
end
