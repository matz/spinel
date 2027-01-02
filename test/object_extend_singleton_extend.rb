# An object with an extend of its own: that method runs, and the module's extended hook does not
class C; end
module M
  def self.extended(o) = puts("hook")
  def hi = 1
end
x = C.new
def x.extend(m) = 123
p x.extend(M)
p x.respond_to?(:hi)
