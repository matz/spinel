# A send of one of Kernel's functions to an object of a program class with no method of the name runs Kernel's
# function (it is private, and a send ignores that); the receiver runs first, once. A class with its own method,
# a public_send and a class with method_missing keep their answers. Where a class below the receiver's has a
# method of the name, the receivers without one run Kernel's; a class below that no program builds has no say,
# and a nil receiver runs Kernel's function too.
def t(l)
  v = yield
  $stdout.puts("#{l} #{v.inspect}")
rescue StandardError => e
  $stdout.puts("#{l} #{e.class} #{e.message}")
end
class R
  def go(x) = x.send(:format, "%03d", 7)
  def tail = self.class.new.send(:format, "%d|", 1)
end
class U
  def format(*a) = :own
end
class Q
  def method_missing(n, *a) = [:mm, n]
end
class V; end
class W < V; end
class X < W
  def rand(*a) = 40 + a.size
  def format(*a) = :x
end
r = R.new
t("fmt") { r.send(:format, "%05.1f", 2.5) }
t("spr") { r.send(:sprintf, "%x", 255) }
t("putc") { r.send(:putc, 65); $stdout.puts }
t("rand") { r.send(:rand, 1) }
t("randr") { r.send(:rand, 3..3) }
t("int") { r.send(:Integer, "7") }
t("puts") { r.send(:puts, "pp") }
t("print") { r.send(:print, "q\n") }
t("p") { r.send(:p, 1, 2) }
t("p0") { r.send(:p) }
t("printf") { r.send(:printf, "%d\n", 5) }
t("raise") { r.send(:raise, ArgumentError, "boom") }
t("sleep") { r.send(:sleep, 0) }
t("__send__") { r.__send__(:format, "%d", 4) }
t("public_send") { r.public_send(:format, "%d", 4) }
t("splat") { a = ["%d-%d", 1, 2]; r.send(:format, *a) }
t("kw") { r.send(:format, "%<a>s", a: 9) }
t("recv once") { (print "E"; r).send(:format, "%d", 6) }
t("recv block") { R.new.tap { print "T" }.send(:sprintf, "%s", 1) }
t("arg once") { r.send(:format, "%d", (print "A"; 8)) }
t("two") { [r.send(:format, "%d", 1), r.send(:format, "%d", 2)] }
t("stmts") { r.send(:print, "S"); r.send(:print, "T\n"); 1 }
t("go") { R.new.go(R.new) }
t("tail") { R.new.tail }
t("own") { U.new.send(:format, "%d", 1) }
t("mm putc") { Q.new.send(:putc, 66); $stdout.puts }
t("mm format") { Q.new.send(:format, "%d", 3) }
t("mm explicit") { Q.new.format("%d", 3) }
n = ARGV.empty? ? R.new : nil
t("nullable") { n.send(:format, "%d", 2) }
v = V.new
t("sub fmt") { v.send(:format, "%d", 2) }
t("sub rand") { v.send(:rand, 1) }
t("sub mid") { W.new.__send__(:format, "%03d", 9) }
t("sub own") { X.new.send(:rand, 3) }
vn = ARGV.empty? ? W.new : nil
t("sub nullable") { vn.send(:rand, 1) }
t("sub stmt") { v.send(:print, "V\n"); 2 }
# a receiver that may be nil: nil runs Kernel's function too, in the dispatch's default arm as well
def r_or_nil(i) = i.odd? ? R.new : nil
def v_or_nil(i) = i.odd? ? V.new : nil
[1, 2].each do |i|
  t("#{i} nil fmt") { r_or_nil(i).send(:format, "%d", i) }
  t("#{i} nil sub") { v_or_nil(i).send(:rand, 1) }
  t("#{i} nil print") { v_or_nil(i).send(:print, "N\n"); i }
end
# a class below whose instances no program makes has no arm: its method is not reached
class Y; end
class Z < Y
  def format(*) = :z
end
y = Y.new
t("unbuilt") { y.send(:format, "%d", 5) }
p y.send(:format, "%d", 6)
# a send of public_send keeps the visibility rules, so the private function raises; a send of send, or a
# public_send of send or __send__, runs it
t("send ps") { r.send(:public_send, :format, "%d", 1) }
t("__send__ ps") { r.__send__(:public_send, :format, "%d", 2) }
t("int ps") { 5.send(:public_send, :format, "%d", 3) }
t("nil ps") { nil.send(:public_send, :format, "%d", 4) }
t("ps puts") { r.send(:public_send, :puts, "x") }
t("ps send") { r.public_send(:send, :format, "%d", 5) }
t("send send") { r.send(:send, :format, "%d", 6) }
t("ps __send__") { r.public_send(:__send__, :sprintf, "%d", 7) }
def ps_yield = yield
t("ps yield") { ps_yield { r.send(:public_send, :format, "%d", 8) } }
t("ps rescue") do
  r.send(:public_send, :sprintf, "%d", 9)
rescue NoMethodError => e
  e.class
end
