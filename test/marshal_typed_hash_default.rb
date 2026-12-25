# A Hash's default value survives Marshal.load into an ivar of any kind of
# Hash: one of Integer or String values alone lost it, and a miss was nil.
class A; attr_accessor :h; def initialize; @h = {"a" => 1}; end; end
class B; attr_accessor :h; def initialize; @h = {"a" => "x"}; end; end
class C; attr_accessor :h; def initialize; @h = {1 => 2}; end; end
class D; attr_accessor :h; def initialize; @h = {1 => "x"}; end; end
class S; attr_accessor :h; def initialize; @h = {a: 1}; end; end
class U; attr_accessor :h; def initialize; @h = {a: 1, b: "x"}; end; end

a = A.new
a.h.default = 7
l = Marshal.load(Marshal.dump(a))
p l.h["none"], l.h.default, l.h
l.h["n"] += 1
p l.h["n"]

b = B.new
b.h.default = "seven"
l = Marshal.load(Marshal.dump(b))
p l.h["none"], l.h.default, l.h

c = C.new
c.h.default = 0
l = Marshal.load(Marshal.dump(c))
p l.h[99], l.h.default, l.h

d = D.new
d.h.default = "seven"
l = Marshal.load(Marshal.dump(d))
p l.h[99], l.h.default, l.h

s = S.new
s.h.default = 7
p Marshal.load(Marshal.dump(s)).h[:none]
u = U.new
u.h.default = 7
p Marshal.load(Marshal.dump(u)).h[:none]

# none set: a miss is nil
p Marshal.load(Marshal.dump(A.new)).h["none"], Marshal.load(Marshal.dump(B.new)).h["none"]
p Marshal.load(Marshal.dump(C.new)).h[99], Marshal.load(Marshal.dump(D.new)).h.default

# ... and once more round
l = Marshal.load(Marshal.dump(Marshal.load(Marshal.dump(a))))
p l.h["none"]
