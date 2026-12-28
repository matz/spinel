# The extend under a condition raises Kernel's own raise where it runs, also
# when the program defines its own Kernel.raise and raise that return. If the
# extend ran on, K.x would answer with Object's x, not the hook.
module Kernel; def self.raise(*a) = :ks_r; end
def raise(*a) = :own_r
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
class Object; def x = "o"; end
module Q; private def x = "q"; end
puts "before"
class Object; extend Q if ARGV.size == 0; end
puts K.x
