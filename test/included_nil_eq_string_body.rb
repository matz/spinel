# NilClass takes its `==` from a module, or answers with an object.
module Named
  def ==(o)
    return true if o == 0
    return nil if o.is_a?(Symbol)
    o.to_s == "none" ? "named" : false
  end
end
class NilClass
  include Named
end

def eq(a, b) = a == b
def name(x) = x ? "none" : nil

p nil == 0, nil == :none, nil == "none", nil == 2
p eq(nil, 0), eq(nil, :none), eq(nil, "none"), eq(nil, 2)
p nil != 0, nil != :none, nil != "none", nil != 2
p name(false) == "none", name(true) == "none", name(false) != "none", name(true) != "none"
p "none".to_sym.to_s == "none"
