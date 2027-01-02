# spinel: gc-stress
# spinel: not-cruby -- ffi_func is Spinel's own; the answers are libc's.
# A String held as an sp_String * handle, handed to a C function's :str argument beside an operand that runs code
# (a call): the operand runs first and the live buffer is read last, so the call takes no copy, and what the operand
# did to the String (it grows here) is what the C function reads. An operand that sets the local keeps the copy: the
# String the local held before it.
module LibC
  ffi_func :strncmp, [:str, :str, :int], :int
  ffi_func :strlen, [:str], :int
end
def grow(s)
  s << "zz"
  s.bytesize
end
a = +"abc"
b = a
b << "de"
t = +"abcde"
u = t
p LibC.strncmp(a, t, t.bytesize) <=> 0
p LibC.strncmp(a, t, grow(a)) <=> 0
p LibC.strlen(a), a, u.size
x = +"q"
y = x
p LibC.strncmp(x, (x = +"qq"), 2) <=> 0
p y
# A closure made earlier that writes the local, called by an operand: the copy
# stays, and the call passes the String the local held before.
z = +"q"
zk = z
f = -> { z = +"qq"; 2 }
p LibC.strncmp(z, "qq", f.call) <=> 0
p zk
