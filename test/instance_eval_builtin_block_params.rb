# An instance_eval's block takes its receiver as any block takes one value, also where the receiver is a builtin's
# object, a class, or one of several classes: optional, rest and keyword parameters, and an Array's elements.
5.instance_eval { |s, t = 2| p s, t }
5.instance_eval { |s, t| p s, t }
"ab".instance_eval { |*s| p s }
"ab".instance_eval { |s, *t| p s, t }
"ab".instance_eval { |s = "none", t = (s * 2)| p s, t }
"ab".instance_eval { |s, t = size| p s, t }
:sym.instance_eval { |s, k: 3| p s, k }
:sym.instance_eval { |s, *, k: to_s, **o| p s, k, o }
nil.instance_eval { |s, t = 1| p s, t }
nil.instance_eval { |*s| p s }
1.5.instance_eval { |s| p s }
{a: 1}.instance_eval { |h, d = size| p h, d }

[1, 2].instance_eval { |a| p a }
[1, 2].instance_eval { |a, b| p a, b }
[1, 2, 3].instance_eval { |a, *b| p a, b }
[1, 2, 3].instance_eval { |a, b = 9, *c, d| p a, b, c, d }
[1].instance_eval { |a, b = size| p a, b }
[1, 2].instance_eval { |*a| p a }
[[1, 2], 3].instance_eval { |(a, b), c| p a, b, c }

class C
  def initialize = @v = 7
  def v = @v
  def self.make = "made"
end

class B < C
end

String.instance_eval { |c, d = name| p c, d }
C.instance_eval { |c, d = make| p c, d }
C.instance_eval { |*c| p c }
C.instance_eval { |k: 5| p k }
C.class_eval { |c, d = 4| p c, d }
C.class_eval { |*c| p c, make }
C.class_eval { |c, *d, k: name| p c, d, k }

[C.new, B.new].each { |o| o.instance_eval { |s, t = 2| p s.v, t } }
[C.new, B.new].each { |o| o.instance_eval { |*s| p s.size, @v } }
[C.new, 5, "x", nil, [3, 4]].each { |o| o.instance_eval { |s, t = 2, *u| p s.class, t, u } }
[C, 5].each { |o| o.instance_eval { |s, t = to_s| p s, t } }

def fwd(o, &b) = o.instance_eval(&b)
fwd(5) { |s, t = 2| p s, t }
fwd("ab") { |*s| p s }
fwd([1, 2]) { |a, b| p a, b }
p(5.instance_eval { |s, t = 2| s + t })
