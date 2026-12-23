# Time#dup and Time#clone: a Time of its own, with the zone; clone keeps the frozen flag and the singleton methods.
t = Time.at(5, 250, :millisecond, in: "+09:00")
def t.tag = 3
d = t.dup
c = t.clone
p d == t, d.equal?(t), c == t, c.equal?(t), d.utc_offset, d.nsec, c.zone
p((d.tag rescue :none), c.tag)
t.freeze
p t.dup.frozen?, t.clone.frozen?, t.clone(freeze: false).frozen?, Time.at(1).clone(freeze: true).frozen?
u = Time.at(0, in: "+01:00")
v = u.dup
v.utc
p u.utc_offset, v.utc_offset
p [Time.at(7)].map(&:dup) == [Time.at(7)], Time.at(7).send(:dup) == Time.at(7), Time.at(7).respond_to?(:dup)
