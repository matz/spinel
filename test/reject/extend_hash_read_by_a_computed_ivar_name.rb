# spinel: reject-unsupported: Object#extend is not supported on a Hash that cannot be followed to every call on it: extended with M at line 9, here it is in an instance variable, and this may read any instance variable
# A read of an instance variable by a computed name may answer the extended Hash.
module M
  def hi = 1
end
class C
  def initialize
    @h = { a: 1 }
    @h.extend M
  end
end
c = C.new
c.instance_variables.each { |n| p c.instance_variable_get(n).hi }
