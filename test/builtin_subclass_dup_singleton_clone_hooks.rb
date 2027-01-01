# spinel: share
# dup.clone on builtin subclasses must not invoke a singleton-only
# initialize_clone / initialize_copy hook, and Array/Hash copies must
# keep their contents when no hook runs.
class WordP < String
  attr_reader :tag
  def initialize_copy(other)
    super
    @tag = :parent_copy
  end
end
class ListP < Array
  attr_reader :tag
  def initialize_copy(other)
    super
    @tag = :parent_copy
  end
end
class TableP < Hash
  attr_reader :tag
  def initialize_copy(other)
    super
    @tag = :parent_copy
  end
end
class SpanP < Range
  attr_reader :tag
  def initialize_copy(other)
    super
    @tag = :parent_copy
  end
end
class StampP < Time
  attr_reader :tag
  def initialize_copy(other)
    super
    @tag = :parent_copy
  end
end

class WordN < String; end
class ListN < Array; end
class TableN < Hash; end
class SpanN < Range; end
class StampN < Time; end

class WordC < String; end
class ListC < Array; end
class TableC < Hash; end
class SpanC < Range; end
class StampC < Time; end

wp = WordP.new("abc")
def wp.initialize_clone(other, freeze: nil)
  super
  @tag = :sg_clone
end
dwp = wp.dup
bwp = [dwp, 1].first
p [dwp.tag, dwp.clone.tag, bwp.clone.tag, wp.clone.tag, bwp.clone(freeze: true).frozen?, dwp.freeze.clone(freeze: false).frozen?]

ap = ListP.new([1, 2])
def ap.initialize_clone(other, freeze: nil)
  super
  @tag = :sg_clone
end
dap = ap.dup
bap = [dap, 1].first
p [dap.tag, dap.clone.tag, bap.clone.tag, ap.clone.tag, bap.clone.to_a, bap.clone(freeze: true).frozen?]

hp = TableP.new
hp["k"] = 7
def hp.initialize_clone(other, freeze: nil)
  super
  @tag = :sg_clone
end
dhp = hp.dup
bhp = [dhp, 1].first
p [dhp.tag, dhp.clone.tag, bhp.clone.tag, hp.clone.tag, bhp.clone["k"], bhp.clone(freeze: true).frozen?]

rp = SpanP.new(1, 3)
def rp.initialize_clone(other, freeze: nil)
  super
  @tag = :sg_clone
end
drp = rp.dup
brp = [drp, 1].first
p [drp.tag, drp.clone.tag, brp.clone.tag, rp.clone.tag, brp.clone.size, brp.clone(freeze: true).frozen?]

tp = StampP.new(2000)
def tp.initialize_clone(other, freeze: nil)
  super
  @tag = :sg_clone
end
dtp = tp.dup
btp = [dtp, 1].first
p [dtp.tag, dtp.clone.tag, btp.clone.tag, tp.clone.tag, btp.clone.year, btp.clone(freeze: true).frozen?]

# No hook on parent, singleton initialize_clone.
wn = WordN.new("hi")
def wn.initialize_clone(other, freeze: nil)
  super
  @x = 1
end
dwn = wn.dup
bwn = [dwn, 1].first
p [dwn.clone.to_s, bwn.clone.to_s, dwn.freeze.clone.frozen?, bwn.clone(freeze: false).frozen?]

an = ListN.new([3, 4])
def an.initialize_clone(other, freeze: nil)
  super
  @x = 1
end
dan = an.dup
ban = [dan, 1].first
p [dan.clone.to_a, ban.clone.to_a, dan.freeze.clone.frozen?, ban.clone(freeze: false).frozen?]

hn = TableN.new("dflt")
hn["a"] = 9
def hn.initialize_clone(other, freeze: nil)
  super
  @x = 1
end
dhn = hn.dup
bhn = [dhn, 1].first
p [dhn.clone["a"], bhn.clone["a"], bhn.clone["miss"], dhn.freeze.clone.frozen?, bhn.clone(freeze: false).frozen?]

rn = SpanN.new(2, 5)
def rn.initialize_clone(other, freeze: nil)
  super
  @x = 1
end
drn = rn.dup
brn = [drn, 1].first
p [drn.clone.size, brn.clone.size, drn.freeze.clone.frozen?, brn.clone(freeze: false).frozen?]

tn = StampN.new(2001)
def tn.initialize_clone(other, freeze: nil)
  super
  @x = 1
end
dtn = tn.dup
btn = [dtn, 1].first
p [dtn.clone.year, btn.clone.year, dtn.freeze.clone.frozen?, btn.clone(freeze: false).frozen?]

# No hook on parent, singleton initialize_copy.
wc = WordC.new("xy")
def wc.initialize_copy(other)
  super
  @x = 2
end
dwc = wc.dup
bwc = [dwc, 1].first
p [dwc.clone.to_s, bwc.clone.to_s]

ac = ListC.new([5, 6])
def ac.initialize_copy(other)
  super
  @x = 2
end
dac = ac.dup
bac = [dac, 1].first
p [dac.clone.to_a, bac.clone.to_a]

hc = TableC.new
hc["b"] = 11
def hc.initialize_copy(other)
  super
  @x = 2
end
dhc = hc.dup
bhc = [dhc, 1].first
p [dhc.clone["b"], bhc.clone["b"]]

rc = SpanC.new(1, 4)
def rc.initialize_copy(other)
  super
  @x = 2
end
drc = rc.dup
brc = [drc, 1].first
p [drc.clone.size, brc.clone.size]

tc = StampC.new(2002)
def tc.initialize_copy(other)
  super
  @x = 2
end
dtc = tc.dup
btc = [dtc, 1].first
p [dtc.clone.year, btc.clone.year]
