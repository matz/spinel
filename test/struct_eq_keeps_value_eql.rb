# A Struct or Data class that defines == keeps CRuby's member-wise eql? and
# hash: Struct#eql? compares members with eql? and Struct#hash folds their
# hashes, and neither consults ==. Spinel excluded such a class from the
# generated member-wise hash and eql? arms, a leftover from when the eql?
# arm ran the == body, and the typed eql? call took the identity path, so
# two member-equal instances were not eql?, no Hash found one by the other
# and Array#uniq kept both. == itself is still the class's own.
E = Struct.new(:n) do
  def ==(o); false; end
end
a = E.new(1); b = E.new(1)
puts [a.eql?(b), [a].eql?([b]), ({ a => 1 }[b]).inspect, [a, b].uniq.size, a == b, a != b, a.hash == b.hash].join(" ")
puts [a.eql?(E.new(2)), [a].eql?([E.new(2)]), ({ a => 1 }[E.new(2)]).inspect, a.eql?(E.new(1.0))].join(" ")

# == of its own and hash of its own: hash is the class's, eql? member-wise
EH = Struct.new(:n) do
  def ==(o); false; end
  def hash; n.hash ^ 3; end
end
c = EH.new(1); d = EH.new(1)
puts [c.eql?(d), [c].eql?([d]), ({ c => 1 }[d]).inspect, [c, d].uniq.size, c == d].join(" ")

ED = Data.define(:n) do
  def ==(o); false; end
end
e = ED.new(n: 1); f = ED.new(n: 1)
puts [e.eql?(f), [e].eql?([f]), ({ e => 1 }[f]).inspect, [e, f].uniq.size, e == f].join(" ")

# a == that is honest about members still gives the same eql? and hash
EQ = Struct.new(:n) do
  def ==(o); o.is_a?(EQ) && n.to_i == o.n.to_i; end
end
puts [EQ.new(1) == EQ.new(1.0), EQ.new(1).eql?(EQ.new(1.0)), ({ EQ.new(1) => 1 }[EQ.new(1)]).inspect, ({ EQ.new(1) => 1 }[EQ.new(1.0)]).inspect].join(" ")

# a Comparable Struct compares == by <=> and eql? by members, as before
CS = Struct.new(:n) do
  include Comparable
  def <=>(o); n <=> o.n; end
end
puts [CS.new(1) == CS.new(1.0), CS.new(1).eql?(CS.new(1.0)), CS.new(1).eql?(CS.new(1)), ({ CS.new(1) => 1 }[CS.new(1)]).inspect].join(" ")

# an eql? of its own is still the one that runs
EE = Struct.new(:n) do
  def eql?(o); true; end
  def hash; 0; end
end
puts [EE.new(1).eql?(EE.new(2)), ({ EE.new(1) => 1 }[EE.new(2)]).inspect].join(" ")
