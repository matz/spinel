# CRuby's StringIO in the corners: fileno/pid nil, fcntl NotImplementedError,
# StringIO.open's block closes the io, seek's whence and closed checks,
# readpartial on a closed io, $/ as gets/readlines/each_line's default
# separator, and puts of an Array that holds itself.
require 'stringio'
p StringIO.new("x").fileno, StringIO.new("x").pid
begin; StringIO.new("x").fcntl; rescue NotImplementedError => e; p e.class; end
io = nil
r = StringIO.open(+"example", "r") { |s| io = s; s.read(3) }
p r, io.closed?
s = StringIO.new("12345678")
[3, -1, 2**16].each { |w| begin; s.seek(0, w); rescue Errno::EINVAL => e; p e.class; end }
s.close
begin; s.seek(5); rescue IOError => e; p e.message; end
c = StringIO.new(+"abc"); c.close
begin; c.readpartial(0); rescue IOError => e; p e.message; end
p StringIO.new("a b\nc d").gets
old = $/
$/ = " "
io = StringIO.new("this is\nan example\nfor x")
p io.gets, io.gets
p StringIO.new("a b c").readlines
seen = []; StringIO.new("a b\nc").each_line { |l| seen << l }; p seen
$/ = old
p StringIO.new("a\nb").gets
ary = [5]
ary << ary
io = StringIO.new
io.puts(ary)
p io.string
