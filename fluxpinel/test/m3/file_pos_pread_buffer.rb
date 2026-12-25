# File#pos= and the pread that takes a buffer
require "tmpdir"
path = File.join(Dir.tmpdir, "file_pos_pread_#{Process.pid}")
File.write(path, "abcdef\nghi\n")
f = File.open(path)
def t = p((yield rescue $!.class))
t { [(f.pos = 3), f.read] }
t { [f.send(:pos=, 3), f.gets] }
t { [(f.pos = 2.7), f.pos] }
t { f.pos = 1; f.pos += 2; f.read(1) }
t { f.pos = -1 }
t { f.pos = nil }
t { f.pos = "a" }
t { f.send(:pos=) }
IO.pipe { |r, _| t { r.pos = 1 } }
t { f.pread(2, 1, nil) }
t { f.pos = 4; f.pread(2, 0); f.pos }
b = +"zz"
t { f.pread(2, 100, b) }
p b
b = +"zz"
t { f.pread(0, 100, b) }
p b
b = +"zz"
t { f.pread(-1, 0, b) }
p b
t { f.pread(1, -1, b) }
p b
t { f.pread(2, 1, b).equal?(b) }
t { f.pread(2, 1, "lit".freeze) }
t { f.pread(20, 1, b) }
t { f.pread(2, 1, b, 4) }
t { f.pread }
t { f.pread(2, 1, 5) }
o = Object.new
def o.to_str = @s ||= +"buf"
t { [f.pread(3, 0, o), o.to_str] }
t { f.pread(nil, 1, b) }
f.close
t { f.pos = 1 }
t { f.pread(1, 0, +"") }
File.delete(path)
