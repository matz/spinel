# A def in a reopened Kernel is a method of Kernel's, which every class
# below Object inherits: method_defined? and its kin answer true of it on
# such a class, a constant or a class held in a variable, by the
# visibility the def has; false with inherit false (Object included, which
# only inherits it), and on a module or a BasicObject subclass.
module Kernel
  def kk = 1
  private def kq = 3
  def kp = 2
  private :kp
end
def top = 2
class C; end
class Bl < BasicObject; end
module M; end

p Object.method_defined?(:kk, false), Object.method_defined?(:kk), Kernel.method_defined?(:kk, false)
p C.method_defined?(:kk), C.private_method_defined?(:kq), C.public_method_defined?(:kq), Bl.method_defined?(:kk)
p Integer.method_defined?(:kk), Comparable.method_defined?(:kk), C.private_method_defined?(:top)
p C.private_method_defined?(:kp), M.method_defined?(:kk)
ks = [C, Bl, Kernel, Comparable, Object, M, String][0..]
ks.each do |k|
  p [k, k.method_defined?(:kk), k.public_method_defined?(:kk), k.private_method_defined?(:kq),
     k.private_method_defined?(:kp), k.private_method_defined?(:top), k.method_defined?(:kk, false)]
end
p C.new.respond_to?(:kk), 5.kk, C.new.send(:kq)
