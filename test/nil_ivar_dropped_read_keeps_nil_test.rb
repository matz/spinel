# A read through a nil @ivar whose value nothing uses may be dropped by the
# C compiler, so a release build does not fault there and goes on. What
# follows must still see @o as nil, as CRuby's `@o.nil?` would: gcc at -O2
# took the pointer as not NULL from the dropped read on, once `go` was
# inlined, and `@o.nil?` answered false and `@o ? 1 : 2` answered 1. A
# compiler that keeps the read raises NoMethodError there instead, so
# each method may answer either way, but never as if @o were set.
class O
  attr_accessor :v
  def initialize = (@v = 1)
end

class H
  def set = (@o = O.new)
  def go
    @o.v
  end
  def gx(x) = x.v
  def nil_after = (go; @o.nil?)
  def cond_after = (go; @o ? 1 : 2)
  def local_after
    x = @o
    gx(x)
    x.nil?
  end
  def value_after = (go; @o)
end

# the answer each method gives where @o is nil and the read is dropped
NIL_ANSWER = { nil_after: true, cond_after: 2, local_after: true, value_after: nil }

def ask(h, m)
  h.send(m)
rescue NoMethodError
  :raised
end

NIL_ANSWER.each do |m, want|
  got = ask(H.new, m)
  puts got == :raised || got == want ? "#{m}: nil" : "#{m}: #{got.inspect}, as if @o were set"
end
h = H.new
NIL_ANSWER.each do |m, want|
  got = ask(h, m)
  puts got == :raised || got == want ? "#{m}: nil" : "#{m}: #{got.inspect}, as if @o were set"
end
h.set
p h.nil_after
p h.cond_after
p h.local_after
p h.value_after.v
