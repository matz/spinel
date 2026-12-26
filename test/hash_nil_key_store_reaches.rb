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
# default, a keyword
class Args
  attr_reader :h
  def initialize; @h = {1 => 1}; end
  def assign = @h[(k = nil)] = k.inspect.size
end
class Post < Args; def put(*r, k) = @h[k] = r.size; end
class Dflt < Args; def put(k = nil) = @h[k] = 4; end
class Kw < Args; def put(v, k:) = @h[k] = v; end
class KwDflt < Args; def put(v, k: nil) = @h[k] = v; end
as = Args.new; as.assign; p as.h
po = Post.new; po.put(5, 6, nil); p po.h
df = Dflt.new; df.put; p df.h
kw = Kw.new; kw.put(7, k: nil); p kw.h
kd = KwDflt.new; kd.put(8); p kd.h
# a positional beside keywords of its name or a `**`, and a required one after
# an optional
class Named < Args; def put(k, **o) = @h[k] = o.size; end
class Spread < Args; def put(k, **o) = @h[k] = o.size; end
class OptReq < Args; def put(v = 1, k) = @h[k] = v; end
na = Named.new; na.put(nil, k: 1); p na.h
sp = Spread.new; op = {z: 1, y: 2}; sp.put(nil, **op); p sp.h
oq = OptReq.new; oq.put(nil); p oq.h
