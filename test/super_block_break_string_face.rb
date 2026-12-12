# A call or super whose block may break answers, when no break is taken, the
# String its method answers; boxed beside the break's value it is that
# String's handle. Inlined and proc-called parents, zsuper and explicit
# arguments, a literal, interpolated or nil-or-String answer, a valued and a
# bare break, value and statement position.
class A1; def m(f); yield; "lit"; end; end
class B1 < A1; def m(f) = super { break "b#{f}" if f } + "!"; end
class C1 < A1; def m(f) = [(super(f) { break if f }), 2]; end
class D1 < A1; def m(f) = super(f) { break 7 if f }; end
class E1 < A1; def m(f); super(f) { break "s" if f }; "after"; end; end
p B1.new.m(1), B1.new.m(nil), C1.new.m(1), C1.new.m(nil), D1.new.m(1), D1.new.m(nil), E1.new.m(1), E1.new.m(nil)
class A2; def m(f); yield; "i#{f}"; end; end
class B2 < A2; def m(f) = super { break "b#{f}" if f } + "!"; end
class C2 < A2; def m(f) = [(super { break if f }), 2]; end
p B2.new.m(1), B2.new.m(nil), C2.new.m(1), C2.new.m(nil)
class A3; def m(f); yield; f ? "y" : nil; end; end
class B3 < A3; def m(f) = [(super { break "b" if f == 2 }), 1]; end
p B3.new.m(1), B3.new.m(nil), B3.new.m(2)
class A4; def m(f, &b); b.call(1); "p#{f}"; end; end
class B4 < A4; def m(f) = super { break "b#{f}" if f } + "!"; end
class C4 < A4; def m(f) = [(super(f) { break if f }), 2]; end
class D4 < A4; def m(f) = super(f) { break 1.5 if f }; end
p B4.new.m(1), B4.new.m(nil), C4.new.m(1), C4.new.m(nil), D4.new.m(1), D4.new.m(nil)
class A5; def m; yield; "base"; end; end
class B5 < A5; def m(f); v = super() { break +"brk" if f }; w = v.dup; w << "+"; [v, w]; end; end
p B5.new.m(true), B5.new.m(false)

# the same through a plain call of a method of the program's
def y1(f); yield; "lit"; end
def y2(f); yield; "i#{f}"; end
def y3(f); yield; f ? "y" : nil; end
def y4(f, &b); b.call; "p#{f}"; end
def k1(f) = y1(f) { break "b#{f}" if f } + "!"
def k2(f) = [(y2(f) { break if f }), 2]
def k3(f) = [(y3(f) { break "b" if f == 2 }), 1]
def k4(f) = y4(f) { break "b#{f}" if f } + "!"
def k5(f) = [(y4(f) { break 1.5 if f }), 2]
def k6(f); y2(f) { break "s" if f }; "after"; end
p k1(1), k1(nil), k2(1), k2(nil), k3(1), k3(nil), k3(2), k4(1), k4(nil), k5(1), k5(nil), k6(1), k6(nil)
