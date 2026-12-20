# A bare constant read in a Kernel method finds a module the Kernel body
# opens under `if`, where another module of the leaf's name exists
# elsewhere in the program.
module Z; end
class Z::Late; def self.w = :z; end
module Kernel
  if ARGV.empty? then module Late; def self.w = :k; end end
end
module Kernel
  def late_k = Late.w
end
p 1.late_k
p "s".late_k

class Integer::Again; def self.w = :int; end
if ARGV.empty? then module Kernel::Again; def self.w = :kernel; end end
module Kernel
  def again_k = Again.w
end
p again_k
p Z::Late.w, Integer::Again.w
