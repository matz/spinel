# A call on self whose method a subclass undefines: `==` has the type of what method_missing gives, and a refused
# public_send tells the class of the object.
class A
  def ==(o) = [1]
  def same = self == 1
end
class B < A
  undef_method :==
  def method_missing(name, *args) = "#{name} #{args}"
  def respond_to_missing?(name, all = false) = name == :==
end
p A.new.same, B.new.same

# a subclass's own == of another type
class C < A; def ==(o) = :own; end
p C.new.same

class K; private def hid = 1; def call_hid = public_send(:hid); end
class L < K; end
class M < K; end
def try(o)
  o.call_hid
rescue NoMethodError => e
  puts e.message
end
try(L.new)
try(M.new)
class M; undef_method :hid; end
try(L.new)
try(M.new)
