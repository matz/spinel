# `min` answers an element: the nested Array it answers is written before
# the macro runs, so the constant stays a name and the program is refused.
RESERVED = [[:safe]]
RESERVED.min << :blocked
class C
  def self.f(n)
    attr_accessor(n) if RESERVED.include?([:safe])
  end
  f :a
end
p C.instance_methods(false).sort
