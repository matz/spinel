# main's define_method runs on main, and a def beside it still answers on another receiver
define_method(:dm) { |x, y = 2| [:dm, x, y, self.class] }
public def tag(x) = [:tag, x, self.class]
class C; end
p dm(1), dm(3, 4)
p C.new.tag(5), 6.tag(7), "s".tag(8)
p [C.new, 9].map { |e| e.tag(10) }
p respond_to?(:dm, true), C.new.respond_to?(:tag)
