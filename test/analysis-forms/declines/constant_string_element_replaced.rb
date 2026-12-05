# The constant's elements are Strings the program can change (not literals
# frozen by default): `first` hands one on and it is replaced before the
# macro runs, so the constant stays a name and the program is refused.
RESERVED = ["sa" + "fe"]
RESERVED.first.replace("blocked")
class C
  def self.f(n)
    attr_accessor(n) unless RESERVED.include?(n.to_s)
  end
  f :safe
  f :blocked
end
p C.instance_methods(false).sort
