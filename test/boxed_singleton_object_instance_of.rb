# An object with singleton methods read out of a box is an instance of its
# class, as the typed object is: both the constant and the rooted path ask.
class Box; end
class Sub < Box; end
so = Box.new
def so.extra = 1
ss = Sub.new
def ss.extra = 2
def kinds(o) = [o.instance_of?(Box), o.instance_of?(::Box), o.instance_of?(Sub), o.is_a?(Box), o.class]
p kinds(so)
p kinds(Box.new)
p kinds(ss)
p kinds(Sub.new)
p kinds(nil)
p [so, ss, 3].map { |e| e.instance_of?(Box) }
plain = Object.new
def plain.extra = 3
p [plain, 4].map { |e| e.instance_of?(Object) }
