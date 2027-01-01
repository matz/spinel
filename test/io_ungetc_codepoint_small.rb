# IO#ungetc of an Integer within 31 bits: a codepoint pushes back its
# UTF-8 bytes, and one past U+10FFFF is RangeError, on any word size.
path = "#{ENV.fetch("TMPDIR", "/tmp")}/spinel_io_ungetc_small_#{Process.pid}.txt"
File.binwrite(path, "xyz")
f = File.open(path)
[65, 0x3042, 0x10FFFF, 0x110000, 0x7FFFFFFF].each do |c|
  f.rewind
  f.ungetc(c)
  p f.read(5).bytes
rescue RangeError => e
  p [e.class, e.message]
end
f.close
File.delete(path)

r, w = IO.pipe
w.close
r.ungetc("\0b")
p r.read.bytes
r.close
