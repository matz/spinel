# super_method of a Method of a Kernel method held in a local that may be
# nil: nothing is above Kernel's method, so it is nil.
class C
  alias fresh to_s
end
m = C.new.method(:fresh)
m = nil if ARGV.size > 99
p m.super_method

class D
  attr_accessor :size if ARGV.size > 99
  alias ins inspect
end
k = D.new.method(:ins)
k = nil if ARGV.size > 99
p k.super_method
