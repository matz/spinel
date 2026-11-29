# A send of a private top-level def reaches it whatever its visibility, on
# an instance of a class with a method_missing too: the hook answers only
# a public_send while the def is private, or a dot call.
def tq = yield rescue $!.message.gsub(/0x\h+/, "0xX")[0, 70]
class MM; def method_missing(n, *a) = [:mm, n, a]; end
def s(o) = [tq { o.send(:pv, 1) }, tq { o.__send__(:pv, 2) }, tq { o.public_send(:pv, 3) }, tq { o.pv(4) }]
def pv(x) = [:pv, x]
p s(MM.new), s(3)
public :pv
p s(MM.new), s(3)
private :pv
p s(MM.new), s(3), [MM.new, 5].map { |v| v.send(:pv, 6) }
