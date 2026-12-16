# A mutable subject stays mutable. Each match keeps the frozen value it saw.
s = +"abc"
m = /b/.match(s)
p m.string.frozen?, m.string.equal?(m.string), m.string.equal?(s)
s.setbyte(1, 120)
p m.string, s
at = /x/.match(s, 1)
p at.string.frozen?, at.string
s << "!"
p at.string
s =~ /x/
p $~.string.frozen?, $~.string.equal?($~.string)
fixed = "fixed".freeze
p /x/.match(fixed).string.equal?(fixed)
