require "stringio"
# reopen(stringio) attaches to the argument's core and leaves the copies their own
a = StringIO.new(+"abc"); b = a.dup; c = StringIO.new(+"XYZ"); b.reopen(c)
p a.string, b.string, c.string
b.read(2); p a.pos, b.pos, c.pos
a.close_read; p a.closed_read?, b.closed_read?, c.closed_read?
d = StringIO.new(+"q"); e = d.dup; d.reopen(+"zz"); p e.string
f = StringIO.new(+"r", "r"); g = StringIO.new(+"w"); g.close_write; f.reopen(g); p f.closed_write?, f.closed_read?
