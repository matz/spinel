# An alias of a top-level def made after a call on another receiver that
# reaches it: the call reads the alias's version cells, which its
# history writes as for a def. Before the alias the name is undefined;
# after it, private or public as the original is.
def tq = yield rescue $!.message.gsub(/0x\h+/, "0xX")[0, 70]
class C; end
def g(o) = tq { o.ali(2) }
def h(o) = tq { o.pw(3) }
def orig(x) = x + 1
public def pv(x) = [:pv, x * 2, self.class]
p g(5), h(C.new), h(4)
alias ali orig
alias pw pv
p g(5), h(C.new), h(4), h("s")
