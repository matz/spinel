# spinel: gc-stress
# StringIO#dup and #clone: the copy shares the String, position, line
# number and encoding with the source; each has its own closed sides.
require "stringio"

a = StringIO.new(+"abc\ndef\nghi")
a.gets
b = a.dup
p b.pos
p b.lineno
p a.string.equal?(b.string)
p b.gets
p a.pos
p a.lineno
b.write("XY")
p a.string
a.rewind
p b.pos
b.lineno = 7
p a.lineno
b.string = +"zz"
p a.string
p a.read

c = StringIO.new(+"abcdef")
d = c.clone
d.close_read
p [c.closed_read?, c.closed?, d.closed_read?]
d.close
p [c.closed?, d.closed?]
p c.read(2)
p d.dup.closed_read?

e = StringIO.new(+"x")
f = e.dup
f.set_encoding("BINARY")
p e.external_encoding
e.write("é")
p f.string

g = StringIO.new(+"abc", "r")
p g.dup.closed_write?
p (g.dup.write("x") rescue $!.class)
p g.clone.closed_read?

h = StringIO.new
i = h.clone
i << "one"
i.puts "two"
p h.string
p h.pos

j = StringIO.new(+"0123456789")
copies = []
50.times { copies << j.dup }
GC.start
copies.each { |k| k.read(1) }
p j.pos
p copies.last.pos
p copies.map { |k| k.string.equal?(j.string) }.all?

fz = StringIO.new(+"abc").freeze
[-> { fz.dup }, -> { fz.clone }].each do |f|
  begin
    f.call
  rescue => e
    p [e.class, e.message.sub(/0x\h+/, "XX")]
  end
end
p StringIO.new(+"abc").clone.frozen?
