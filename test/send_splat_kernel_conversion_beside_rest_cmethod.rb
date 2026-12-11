# A send on a receiver that may be a module whose own Integer and Float
# take a rest: that method keeps the splat, and Kernel's function on any other
# receiver takes each element as an argument (Delegator's
# `target.__send__(m, *args, &block)` beside OpenSSL::ASN1.Integer)
module Conv
  def self.Integer(*a) = "Conv.Integer#{a.inspect}"
  def self.Float(*a) = "Conv.Float#{a.inspect}"
end
class Plain; end
def via(t, m, *args) = t.__send__(m, *args)
p via(Conv, :Integer, "1"), via(Conv, :Float, "2", 3)
p via(Plain.new, :Integer, "12"), via(Plain.new, :Integer, "ff", 16), via(Plain.new, :Float, "1.5")
p(begin; via(Plain.new, :Integer); rescue ArgumentError => e; e.message; end)
p(begin; via(Plain.new, :Float, "1", 2); rescue ArgumentError => e; e.message; end)
