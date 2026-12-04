# A call of a name that runs ahead of one class's def of it leaves the other
# classes' defs of the name alone: a `self.` call of a top-level def beside a
# later undef elsewhere, a public_send refused for its visibility (its
# NoMethodError names self, which initialize writes on after), and a builder
# under `unless defined?` with a header reopening it.
def pv(*a) = [:top, a]
class I
  def t = self.pv(1)
end
p I.new.t
class Un
  undef_method :pv
end

(public_send(:hid) rescue p $!.class)
class E
  def initialize
    @e = 1
    begin; public_send(:hid); rescue NoMethodError => x; $x = x; end
    @e = 2
  end
  def e = @e
  private def hid = 3
end
p E.new.e, $x.receiver.e, $x.message

o = Object.new
(o.bq rescue p :nob)
p defined?(Bq)
Bq = Class.new { def bq = 7 } unless defined?(Bq)
class Bq; def k = 8; end
p defined?(Bq), Bq.new.k, Bq.new.bq
