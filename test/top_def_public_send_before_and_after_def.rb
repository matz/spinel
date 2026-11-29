# A call that reaches a top-level def defined after its method, run both
# before and after the def: a public_send on self, or a call on an explicit
# receiver, raises CRuby's undefined method error before the def has run,
# and after it runs a public def or raises a private one's error, naming
# the receiver; with two versions, the one that is live. A def that
# yields runs on the receiver with the call's block, by the version that
# is live, and so does one a loop defines under a condition
class R; def go = send(:ps); end
$n = 0
def bump = ($n += 1)
def ps = public_send(:later, 4)
def pp = public_send(:pub, 4)
def pb = public_send(:pub, 4) { |v| v * 2 }
def ex = 5.later(4)
def ey = "s".pub(4)
def sa = public_send(:later, bump)
def tw = public_send(:two, 1)
def tr = yield rescue $!.message
def all = [tr { ps }, tr { :q.send(:ps) }, tr { "s".send(:ps) }, tr { R.new.go }, tr { pp }, tr { :q.send(:pp) },
           tr { pb }, tr { :q.send(:pb) }, tr { ex }, tr { ey }, tr { sa }, tr { :q.send(:sa) }, tr { tw }, tr { 3.send(:tw) }]
p all, $n
def later(x) = [:later, self.class, x]
public def pub(x) = [:pub, self.class, x, (yield(x) if block_given?)]
def two(x) = [:priv, x]
p all, $n
public def two(x) = [:pub, self.class, x]
p all, $n
i = 0
while i < 2
  p [tr { :q.send(:tw) }, tr { tw }]
  def two(x) = [:again, x] if i == 0
  i += 1
end
def bb = public_send(:blk2, 2) { |v| v + 1 }
def bs = tr { :s.blk3(3) { |v| v + 10 } }
p [tr { bb }, tr { :q.send(:bb) }]
public def blk2(x) = [:a, self.class, yield(x)]
p [tr { bb }, tr { :q.send(:bb) }]
public def blk2(x) = [:b, self.class, yield(x)]
p [tr { bb }, tr { :q.send(:bb) }]
2.times do |k|
  p bs
  public def blk3(x) = [self.class, yield(x)] if k == 0
end
