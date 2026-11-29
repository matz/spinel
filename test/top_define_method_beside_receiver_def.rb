# main's define_method runs on main, and a def beside it still answers on another receiver
define_method(:dm) { |x, y = 2| [:dm, x, y, self.class] }
public def tag(x) = [:tag, x, self.class]
class C; end
p dm(1), dm(3, 4)
p C.new.tag(5), 6.tag(7), "s".tag(8)
p [C.new, 9].map { |e| e.tag(10) }
p respond_to?(:dm, true), C.new.respond_to?(:tag)
# A call on another receiver never runs the block with main's self, also
# through an alias, a chain of aliases or a history the cells tell
def main_self?(r) = r.is_a?(Array) && r.last == Object
define_method(:dz) { |x| [:dz, x, self.class] }
alias dz2 dz
alias dz3 dz2
public :dz2, :dz3
p [C.new, 11].map { |e| main_self?((e.dz(1) rescue nil)) }
p [C.new, 12].map { |e| [main_self?((e.dz2(2) rescue nil)), main_self?((e.dz3(3) rescue nil))] }
public def pw(x) = [:pw, x, self.class]
alias pw2 pw
def g(o) = (o.pw2(4) rescue nil)
p main_self?(g(C.new)), main_self?(g(13))
public def pw(x) = [:pwb, x, self.class] unless ARGV.size > 5
alias pw2 pw unless ARGV.size > 5
p main_self?(g(C.new)), main_self?(g(13)), dz(5), dz2(6)
