require "stringio"
# clone(freeze:) on a subclass, and a reopen mode reaching the copies
class Lg < StringIO; end
p Lg.new(+"abc").clone(freeze: true).frozen?, Lg.new(+"abc").clone(freeze: false).frozen?
p StringIO.new(+"abc").clone(freeze: true).frozen?, StringIO.new(+"abc").clone(freeze: false).frozen?
f = ARGV.empty?
p Lg.new(+"abc").clone(freeze: f).frozen?, Lg.new(+"abc").clone(freeze: nil).frozen?
z = Lg.new(+"abc"); z.freeze
def t; p yield; rescue => e; p e.class; end
t { z.clone(freeze: false).frozen? }
t { z.clone.frozen? }
c = StringIO.new(+"abcd"); d = c.dup; d.reopen(+"ef", "r")
p c.closed_write?, c.closed_read?, c.closed?
t { c.write("x") }
e = StringIO.new(+"abcd"); f = e.dup; f.reopen(+"ef", "w")
p e.closed_write?, e.closed_read?
t { e.read }
t { e.close_read }
g = StringIO.new(+"abcd", "r"); h = g.dup; h.reopen(+"ef", "w")
p g.closed_write?, g.closed_read?, h.closed_write?, h.closed_read?
i = StringIO.new(+"abcd"); j = i.dup; j.reopen(+"ef", "r"); j.reopen(+"gh", "r+")
p i.closed_write?
t { i.write("I") }
p i.string
k = StringIO.new(+"abcd"); l = k.dup; l.reopen(+"zz")
p k.closed_write?, k.string
# append, the mode and the String's frozen state are the copies' too; each closed side is one object's
def st(x) = [x.closed_read?, x.closed_write?, x.closed?]
s = StringIO.new(+"abc"); u = s.dup; u.reopen(+"def", "a+"); s.write("X"); p s.string, u.string
s = StringIO.new(+"abc"); u = s.dup; u.reopen(+"def", "r"); s.reopen(+"xyz", "r+"); p st(u); t { u.write("Q") }
s = StringIO.new(+"abc"); u = s.dup; u.reopen("def".freeze); s.string = +"xyz"; p st(s); t { s.write("Q") }
s = StringIO.new(+"abc", "r"); u = s.dup; s.reopen(+"xyz", "r+"); p st(s), st(u); t { u.write("Q") }
s = StringIO.new("abc".freeze); u = s.dup; u.reopen(+"xyz", "w"); p st(s), st(u); t { s.close_write }
s = StringIO.new(+"abc"); u = s.dup; s.close_read; u.reopen(+"l", "r"); p st(s); t { s.seek(0) }
s = StringIO.new(+"abc", "a"); s.string = +"qq"; s.pos = 0; s.write("Z"); p s.string
