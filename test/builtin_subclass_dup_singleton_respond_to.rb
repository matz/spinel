# spinel: share
# Boxed respond_to? reads the instance's current class rather than its
# singleton layout class, so dup still responds to inherited methods
# and drops private singleton methods.
module Labeled
  def mod_label = :mod
end

class Word < String
  include Labeled
  def label = :class
end
class Mid < String
  def mid_label = :mid
end
class GrandWord < Mid; end
AnonWord = Class.new(String) do
  def label = :anon
end
class List < Array
  def label = :class
end
class Table < Hash
  def label = :class
end
class Span < Range
  def label = :class
end
class Stamp < Time
  def label = :class
end

w = Word.new("a")
bw0 = [w, 1].first
p [bw0.respond_to?(:label), bw0.respond_to?(:mod_label)]
class << w
  def label = :singleton
  def mod_label = :sg_mod
  private def secret = :shh
end
bw = [w, 1].first
p [w.dup.label, bw.dup.label, w.dup.respond_to?(:label), bw.dup.respond_to?(:label), bw.clone(freeze: false).respond_to?(:label)]
p [bw.dup.respond_to?(:mod_label), bw.clone(freeze: false).respond_to?(:mod_label)]
p [w.respond_to?(:secret), w.respond_to?(:secret, true), bw.dup.respond_to?(:secret), bw.dup.respond_to?(:secret, true), bw.clone(freeze: false).respond_to?(:secret, true)]

gw = GrandWord.new("g")
bgw0 = [gw, 1].first
p bgw0.respond_to?(:mid_label)
def gw.mid_label = :sg_mid
bgw = [gw, 1].first
p [bgw.dup.mid_label, bgw.dup.respond_to?(:mid_label), bgw.clone(freeze: false).respond_to?(:mid_label)]

aw = AnonWord.new("n")
baw0 = [aw, 1].first
p baw0.respond_to?(:label)
def aw.label = :sg_anon
baw = [aw, 1].first
p [baw.dup.label, baw.dup.respond_to?(:label), baw.clone(freeze: false).respond_to?(:label)]

a = List.new([1])
ba0 = [a, 1].first
def a.label = :singleton
ba = [a, 1].first
p [ba0.respond_to?(:label), ba.dup.label, ba.dup.respond_to?(:label), ba.clone(freeze: false).respond_to?(:label)]

h = Table.new
bh0 = [h, 1].first
def h.label = :singleton
bh = [h, 1].first
p [bh0.respond_to?(:label), bh.dup.label, bh.dup.respond_to?(:label), bh.clone(freeze: false).respond_to?(:label)]

r = Span.new(1, 2)
br0 = [r, 1].first
def r.label = :singleton
br = [r, 1].first
p [br0.respond_to?(:label), br.dup.label, br.dup.respond_to?(:label), br.clone(freeze: false).respond_to?(:label)]

t = Stamp.new(2000)
bt0 = [t, 1].first
def t.label = :singleton
bt = [t, 1].first
p [bt0.respond_to?(:label), bt.dup.label, bt.dup.respond_to?(:label), bt.clone(freeze: false).respond_to?(:label)]

class RtmWord < String; end
rw = RtmWord.new("abc")
def rw.respond_to_missing?(name, include_private = false) = name == :ghost || super
p [rw.respond_to?(:ghost), rw.dup.respond_to?(:ghost), rw.clone(freeze: false).respond_to?(:ghost)]
p [rw, rw.dup, rw.clone(freeze: false)].map { |x| x.respond_to?(:ghost) }

class RtmList < Array; end
rl = RtmList.new([1, 2])
def rl.respond_to_missing?(name, include_private = false) = name == :ghost || super
p [rl.respond_to?(:ghost), rl.dup.respond_to?(:ghost), rl.clone(freeze: false).respond_to?(:ghost)]
p [rl, rl.dup, rl.clone(freeze: false)].map { |x| x.respond_to?(:ghost) }

class RtmNilWord < String; end
rnw = RtmNilWord.new("abc")
def rnw.respond_to_missing?(name, include_private = false) = nil
p [rnw.respond_to?(:ghost), rnw.dup.respond_to?(:ghost)]

class RtmIdxWord < String; end
riw = RtmIdxWord.new("abc")
def riw.respond_to_missing?(name, include_private = false) = "foo bar".index(name.to_s)
p [riw.respond_to?(:foo), riw.dup.respond_to?(:foo), riw.clone(freeze: false).respond_to?(:foo)]
