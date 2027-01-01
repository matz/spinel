# The taint pass's question "may this constant's value be a class" is one
# least fixpoint over the program's methods, instance variables and locals
# (sd_cls_solve): the answer does not depend on which constant asks first,
# and chains of methods or of locals that name each other twice cost one walk
# per round, not one per path (25 levels each here).

class Name < String
  def shout = upcase + "!"
end

#: (String) -> String
def echo(s) = s

# An instance variable a method writes a reflective call's class into, read
# back by another method that a later constant calls: K holds the class.
def first_a
  x = Object.const_get(:Name)
  @v = x
  x = first_b
  x
end
def first_b = @v
FIRST = first_a
K = first_b
k = K.new("ab")
p echo(k), echo(k).class, k.shout

def f0(flag) = flag ? f0(false) : nil
def f1(flag) = flag ? f0(true) : f0(false)
def f2(flag) = flag ? f1(true) : f1(false)
def f3(flag) = flag ? f2(true) : f2(false)
def f4(flag) = flag ? f3(true) : f3(false)
def f5(flag) = flag ? f4(true) : f4(false)
def f6(flag) = flag ? f5(true) : f5(false)
def f7(flag) = flag ? f6(true) : f6(false)
def f8(flag) = flag ? f7(true) : f7(false)
def f9(flag) = flag ? f8(true) : f8(false)
def f10(flag) = flag ? f9(true) : f9(false)
def f11(flag) = flag ? f10(true) : f10(false)
def f12(flag) = flag ? f11(true) : f11(false)
def f13(flag) = flag ? f12(true) : f12(false)
def f14(flag) = flag ? f13(true) : f13(false)
def f15(flag) = flag ? f14(true) : f14(false)
def f16(flag) = flag ? f15(true) : f15(false)
def f17(flag) = flag ? f16(true) : f16(false)
def f18(flag) = flag ? f17(true) : f17(false)
def f19(flag) = flag ? f18(true) : f18(false)
def f20(flag) = flag ? f19(true) : f19(false)
def f21(flag) = flag ? f20(true) : f20(false)
def f22(flag) = flag ? f21(true) : f21(false)
def f23(flag) = flag ? f22(true) : f22(false)
def f24(flag) = flag ? f23(true) : f23(false)
def f25(flag) = flag ? f24(true) : f24(false)
DEEP = f25(false)
p DEEP

def chain
  x0 = nil
  x1 = x0
  x1 = x0
  x2 = x1
  x2 = x1
  x3 = x2
  x3 = x2
  x4 = x3
  x4 = x3
  x5 = x4
  x5 = x4
  x6 = x5
  x6 = x5
  x7 = x6
  x7 = x6
  x8 = x7
  x8 = x7
  x9 = x8
  x9 = x8
  x10 = x9
  x10 = x9
  x11 = x10
  x11 = x10
  x12 = x11
  x12 = x11
  x13 = x12
  x13 = x12
  x14 = x13
  x14 = x13
  x15 = x14
  x15 = x14
  x16 = x15
  x16 = x15
  x17 = x16
  x17 = x16
  x18 = x17
  x18 = x17
  x19 = x18
  x19 = x18
  x20 = x19
  x20 = x19
  x21 = x20
  x21 = x20
  x22 = x21
  x22 = x21
  x23 = x22
  x23 = x22
  x24 = x23
  x24 = x23
  x25 = x24
  x25 = x24
  x25
end
CHAIN = chain
p CHAIN

h = { "" => "" }
h.delete("")
h["n"] = echo("plain")
p h
