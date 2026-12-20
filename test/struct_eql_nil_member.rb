# A Struct or Data whose Integer or Float member sometimes holds nil keeps
# the member in a numeric slot beside a nil bit. The generated eql? arm
# (sp_gen_obj_eql, which Array#eql? and Hash lookups reach) boxed the slot
# alone, so an instance holding nil was eql? to one holding 0, and found
# it as a Hash key; CRuby says nil and 0 differ. The arm now boxes each
# member through its nil bit, as the hash and == arms always did.
P = Struct.new(:n)
a = P.new(nil); b = P.new(0)
puts [a.eql?(b), [a].eql?([b]), ({ a => 1 }[b]).inspect, a == b].join(" ")
puts [a.eql?(P.new(nil)), [a].eql?([P.new(nil)]), ({ a => 1 }[P.new(nil)]).inspect].join(" ")
puts [P.new(1).eql?(P.new(1)), [P.new(1)].eql?([P.new(1)]), ({ P.new(1) => 1 }[P.new(1)]).inspect].join(" ")

F = Struct.new(:x)
c = F.new(nil); d = F.new(0.0)
puts [c.eql?(d), [c].eql?([d]), ({ c => 1 }[d]).inspect, [c].eql?([F.new(nil)])].join(" ")
puts [F.new(1.5).eql?(F.new(1.5)), [F.new(1.5)].eql?([F.new(1.5)])].join(" ")

# a Struct class with a hash of its own but no eql? compares its members too
H = Struct.new(:n) do
  def hash; 0; end
end
e = H.new(nil); f = H.new(0)
puts [e.eql?(f), [e].eql?([f]), ({ e => 1 }[f]).inspect, [e].eql?([H.new(nil)])].join(" ")

D = Data.define(:n)
g = D.new(n: nil); h = D.new(n: 0)
puts [g.eql?(h), [g].eql?([h]), ({ g => 1 }[h]).inspect, [g].eql?([D.new(n: nil)])].join(" ")

# two members, nil in either place
Q = Struct.new(:a, :b)
puts [[Q.new(nil, 1)].eql?([Q.new(0, 1)]), [Q.new(1, nil)].eql?([Q.new(1, 0)]), [Q.new(nil, nil)].eql?([Q.new(nil, nil)])].join(" ")
