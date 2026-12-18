# a `when` pattern held boxed asks its class's === and tests the answer as
# `if` tests it: 0, 0.0, a String, a Symbol and an object are true, nil is
# false, with or without a block parameter, in a method and in a block
class Mi;  def ===(x) = 0; end
class Mn;  def ===(x) = nil; end
class Ms;  def ===(x) = "s"; end
class Mf;  def ===(x) = 0.0; end
class My;  def ===(x) = :y; end
class Mo;  def ===(x) = x == 1 ? self : nil; end
class Mq;  def ===(x) = x == 1 ? 3 : nil; end
class Mfl; def ===(x) = x == 1; end
class Mb;  def ===(x, &b) = x == 1 ? 7 : nil; end
def t(m, v) = case v; when m then :hit; else :miss; end
ms = [Mi.new, Mn.new, Ms.new, Mf.new, My.new, Mo.new, Mq.new, Mfl.new, Mb.new]
p ms.map { |m| t(m, 1) }
p ms.map { |m| t(m, 2) }
mi, mn, mo, mq, mb = Mi.new, Mn.new, Mo.new, Mq.new, Mb.new
p [(case 1; when mi then :a; else :b; end), (case 2; when mq then :a; else :b; end)]
p [(case 1; when mn then :a; else :b; end), (case 1; when mo then :a; when mq then :c; else :b; end)]
p [(case 1; when mb then :a; else :b; end), (case 2; when mb then :a; else :b; end)]
#: (Integer?) -> Symbol
def u(v) = case v; when Mq.new then :hit; else :miss; end
p u(1), u(nil), u(2)
p [1, 2].map { |v| case v; when Mq.new then :h; else :m; end }
p [1, "a"].map { |v| case v; when Mq.new then :h; else :m; end }
