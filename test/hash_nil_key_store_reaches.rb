# A store whose Integer key may be nil, into a Hash an instance variable, a
# parameter, a block's outer local, a global or a constant holds.
def pick(f) = f ? 1 : nil
class Counts
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def add(k) = @h[k] = 2
  def bump(k) = @h[k] += 1
  def put(k) = @h.store(k, 7)
end
c = Counts.new
c.add(pick(false))
p c.h, c.h[nil], c.h.key?(nil)
c.add(pick(true))
c.bump(pick(false))
p c.h
c.put(pick(false))
p c.h, c.h.keys
def put(h, k) = h.store(k, 5)
h = {1 => 1}
put(h, pick(false))
p h
[3].each { |x| h.store(pick(false), x) }
p h, h.size
class Memo
  def initialize; @m = {}; end
  def at(k) = @m[k] ||= k.to_s
  def all = @m
end
m = Memo.new
m.at(4); m.at(pick(false))
p m.all
$g = {2 => "a"}
def gs(k) = $g[k] = "z"
gs(pick(false))
p $g
K = {1 => 1.5}
K[pick(false)] = 2.5
p K
g = {}
[1, 2, 1].each { |i| k = [nil, 5].at(i - 1); g[k] = i }
p g
f = {1.5 => 1}
def ff(h, k) = h[k] = 9
ff(f, "x".empty? ? 2.5 : nil)
p f
n = {1 => 1}
def plain(h, k) = h[k] = 3
plain(n, 2)
p n, n.sum { |k, v| k + v }
# a key a guard cleared, or an `||` gives a value, is never nil
class Guarded
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def add(f)
    k = pick(f)
    return :none unless k
    @h[k] = 2
  end
  def dflt(f) = @h[pick(f) || 8] = 4
end
gd = Guarded.new
p gd.add(false), gd.add(true)
gd.dflt(false)
p gd.h
def key(f) = pick(f) || 8
gd.h[key(false)] = 5
p gd.h
# each only through its own store: `+=`, a block, a chain of calls, a `&&`, a
# recursion
class Tally
  attr_reader :h
  def initialize; @h = Hash.new(0); @h[1] = 1; end
  def bump(k) = @h[k] += 1
end
ta = Tally.new
ta.bump(pick(false)); ta.bump(pick(false))
p ta.h
bl = {1 => 1}
[3].each { |x| bl[pick(false)] = x }
p bl
def f1 = f2
def f2 = f3
def f3 = f4
def f4 = f5
def f5 = f6
def f6 = f7
def f7 = $g.empty? ? 1 : nil
class Chain
  attr_reader :h
  def initialize; @h = {1 => 1}; @i = {1 => 1}; @j = {1 => 1}; end
  def add = @h[f1] = 1
  def both(k) = @i[k && k + 1] = 2
  def down(n) = @j[last(n)] = 3
  def all = [@h, @i, @j]
end
def last(n) = n > 0 ? last(n - 1) : nil
ch = Chain.new
ch.add; ch.both(pick(false)); ch.down(3)
p ch.all
# an assignment as the key, a parameter after a rest, one left to its nil
# default, a keyword. Each case builds its own Hash, so that none widens another's
class Asgn
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put = @h[(k = nil)] = k.inspect.size
end
class Post
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(*r, k) = @h[k] = r.size
end
class Dflt
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(k = nil) = @h[k] = 4
end
class Kw
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(v, k:) = @h[k] = v
end
class KwDflt
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(v, k: nil) = @h[k] = v
end
oasgn = Asgn.new; oasgn.put; p oasgn.h
opost = Post.new; opost.put(5, 6, nil); p opost.h
odflt = Dflt.new; odflt.put; p odflt.h
okw = Kw.new; okw.put(7, k: nil); p okw.h
okwdflt = KwDflt.new; okwdflt.put(8); p okwdflt.h
# a positional beside keywords of its name or a `**`, and a required one after
# an optional
class Named
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(k, **o) = @h[k] = o.size
end
class Spread
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(k, **o) = @h[k] = o.size
end
class OptReq
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(v = 1, k) = @h[k] = v
end
onamed = Named.new; onamed.put(nil, k: 1); p onamed.h
ospread = Spread.new; ospread.put(nil, **{z: 1, y: 2}); p ospread.h
ooptreq = OptReq.new; ooptreq.put(nil); p ooptreq.h
# a local: written once, again after a nil, before one, by `&&=` and `||=`
class Plain
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(f)
    k = pick(f)
    @h[k] = 2
  end
end
class Again
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(f)
    k = pick(f)
    @h[2] = 1 if k.nil?
    k = 3 unless f.nil?
    @h[k] = 6
  end
end
class Late
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(f)
    k = 4
    k = pick(f) if @h
    @h[k] = 7
  end
end
class AndW
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(f)
    k = 1
    k &&= pick(f)
    @h[k] = 2
  end
end
class OrW
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(f)
    k = pick(f)
    k ||= pick(f)
    @h[k] = 3
  end
end
oplain = Plain.new; oplain.put(false); p oplain.h
oagain = Again.new; oagain.put(nil); p oagain.h
olate = Late.new; olate.put(false); p olate.h
oandw = AndW.new; oandw.put(false); p oandw.h
oorw = OrW.new; oorw.put(false); p oorw.h
# a constructor's argument, a super's, a bare super's, and what a super answers
class Ctor
  attr_reader :h
  def initialize(k, v: 0)
    @h = {1 => 1}
    @h[k] = v
  end
end
p Ctor.new(nil, v: 4).h
class ExpA
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(k) = @h[k] = 5
end
class Exp < ExpA
  def put(f) = super(pick(f))
end
oexp = Exp.new; oexp.put(false); p oexp.h
class BareA
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(k) = @h[k] = 6
end
class Bare < BareA
  def put(k) = super
end
obare = Bare.new; obare.put(nil); p obare.h
class BareSetA
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(k) = @h[k] = 7
end
class BareSet < BareSetA
  def put(k)
    k = pick(k)
    super
  end
end
obareset = BareSet.new; obareset.put(false); p obareset.h
class BareKwA
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(v = 1, w, k:) = @h[k] = v + w
end
class BareKw < BareKwA
  def put(w, k:) = super
end
obarekw = BareKw.new; obarekw.put(3, k: nil); p obarekw.h
class BareOptA
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(v, k = nil) = @h[k] = v
end
class BareOpt < BareOptA
  def put(v) = super
end
obareopt = BareOpt.new; obareopt.put(8); p obareopt.h
class AnsA
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def key(f) = nil
end
class Ans < AnsA
  def key(f) = super
  def put = @h[key(1)] = 9
end
oans = Ans.new; oans.put; p oans.h
class AnsArgA
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def key(f) = pick(f)
end
class AnsArg < AnsArgA
  def key(f) = super(!f)
  def put = @h[key(true)] = 10
end
oansarg = AnsArg.new; oansarg.put; p oansarg.h
class BareRestA
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def put(*r, k) = @h[k] = r.size
end
class BareRest < BareRestA
  def put(*r, k) = super
end
obarerest = BareRest.new; obarerest.put(5, 6, nil); p obarerest.h
