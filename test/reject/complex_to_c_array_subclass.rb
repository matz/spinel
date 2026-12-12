# spinel: reject-unsupported: Kernel#Complex of an object whose #to_c is defined on a subclass of Array or Hash
# ... such an object is boxed as the builtin it extends, so the conversion does not see its class.
class A < Array
  def to_c = Complex(1, 2)
end
p Complex(A.new)
