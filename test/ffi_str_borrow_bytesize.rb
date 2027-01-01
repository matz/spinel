# spinel: gc-stress
# spinel: not-cruby -- ffi_func is Spinel's own; the answers are libc's.
# A mutable String passed with its own bytesize, as a `:binstr` binding passes
# its length, takes the live buffer as one passed alone does (ffi_str_borrow).
module LibC
  ffi_func :strnlen, [:binstr, :size_t], :size_t
  ffi_func :strncmp, [:str, :str, :size_t], :int
end

def len(s) = LibC.strnlen(s, s.bytesize)

s = +"12"
t = s
t << "345"
p len(s), s
1000.times { t << "x" }
p len(s)
u = +"12"
u << "345y"
p LibC.strncmp(s, u, 5), LibC.strncmp(s, u, u.bytesize) == 0
s << "\0tail"
p LibC.strnlen(s, s.bytesize), s.bytesize

class Box
  def initialize = @buf = +"abc"
  def add(x) = @buf << x
  def len = LibC.strnlen(@buf, @buf.bytesize)
end
b = Box.new
b.add("de")
p b.len

# a String the call's other operand grows is read before the growth's copy
def grow(s) = (s << "z").bytesize
p LibC.strnlen(s, grow(s))
