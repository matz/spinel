# Pathname#read, #binread, #readlines, #write and #binwrite take what File's
# take after the path: a length and offset, a separator, limit and chomp:,
# and the open options (mode:, encoding:, binmode:, perm:).
require "pathname"

dir = Pathname.new("/tmp/spinel_pn_rw_args_#{Process.pid}")
dir.mkdir
path = dir + "a.txt"
p path.write("héllo\nworld\n")
p path.read
p path.read(encoding: "UTF-8").encoding.name
p path.read(mode: "rb").encoding.name
p path.read(1, 0)
p path.read(3, 6)
p path.read(nil, 7)
p path.binread
p path.binread(2)
p path.binread(3, 1)
p path.readlines
p path.readlines(chomp: true)
p path.readlines("l")
p path.readlines(nil)
p path.readlines("\n", 3)
p path.write("abc", 2)
p path.read
p path.write("Z", mode: "a")
p path.read
p path.binwrite("\x00\x01", 1)
p path.binread
p path.binwrite("q", mode: "a")
p path.binread

p path.read(nil, nil).size
p path.read(2, nil)
bom = dir + "bom.txt"
bom.binwrite("\xEF\xBB\xBFh\xC3\xA9\nz\n".b)
p bom.read(encoding: "BOM|UTF-8")
p bom.read(mode: "r:BOM|UTF-8").encoding.name
p bom.read(3, 0, encoding: "BOM|UTF-8").encoding.name
p bom.readlines(encoding: "BOM|UTF-8", chomp: true)
p bom.read(encoding: "UTF-8:UTF-8").encoding.name
p bom.read(encoding: Encoding::BINARY).encoding.name
p bom.read(binmode: true).encoding.name
p bom.read(textmode: true).encoding.name
p bom.read(mode: "r+").size
p bom.read(unknown_option: 1).size
p((bom.read(binmode: true, textmode: true) rescue $!))
p((bom.read(mode: "rb", binmode: true) rescue $!))
p((bom.read(2, -1) rescue $!))
p((bom.read(-1) rescue $!))
p bom.readlines(2).size
w = dir + "w.txt"
p w.write("abc", perm: 0o600)
p w.stat.mode & 0o777
p w.write("XY", 1, mode: "r+")
p w.read
p((w.read(mode: "w") rescue $!))
p w.read
p w.binwrite("\xFF".b, 0)
p w.binread
w.delete
bom.delete
path.delete
dir.rmdir
