# A def in a `module Kernel` reopening reads Kernel's own constant before
# Object's of the same name, as a def in a builtin class's reopening reads
# that class's.

class Integer::Late; def self.w = :int_late; end
class Late; def w = :top_late; end
class Integer
  def late_w = Late.w
end
p 1.late_w
module Kernel::Late; def self.w = :kernel_late; end
module Kernel
  def late_k = Late.w
end
p 1.late_k
