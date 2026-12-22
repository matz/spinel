# spinel: not-cruby -- CRuby raises NoMethodError at each `go`; the release build drops the unused read and goes on
# A read through a nil @ivar whose value nothing uses is dropped by the C
# compiler, so a release build does not fault there and goes on. What
# follows must still see @o as nil, as CRuby's `@o.nil?` would: gcc at -O2
# took the pointer as not NULL from the dropped read on, once `go` was
# inlined, and `@o.nil?` answered false and `@o ? 1 : 2` answered 1. A
# rescue or an ensure in the same method keeps gcc from it, so the forms
# cannot be put in a shape CRuby runs to the end.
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

%i[nil_after cond_after local_after value_after].each do |m|
  h = H.new
  begin
    p h.send(m)
  rescue NoMethodError
    puts "#{m}: NoMethodError"
  end
end
h = H.new
p h.nil_after
p h.cond_after
p h.local_after
p h.value_after
h.set
p h.nil_after
p h.cond_after
p h.local_after
p h.value_after.v
