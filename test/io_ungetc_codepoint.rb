# spinel: int64
# IO#ungetc of an Integer pushes back the codepoint in the encoding a read
# answers: UTF-8's bytes on a text File, one byte of ASCII-8BIT on a
# binary one, and a codepoint the encoding has no character for is
# RangeError.
path = "#{ENV.fetch("TMPDIR", "/tmp")}/spinel_io_ungetc_cp_#{Process.pid}.txt"
File.binwrite(path, "abc")
f = File.open(path)
[0x3042, 65, 0xe9, 0x7f, 0x80, 0xD800, 0x110000, -1, 2**32].each do |c|
  f.rewind
  f.ungetc(c)
  p f.read(5)
rescue RangeError => e
  p [e.class, e.message]
end
g = [File.open(path, "rb"), 1][0]
[0x3042, 256, -1, 255, 0].each do |c|
  g.rewind
  g.ungetc(c)
  p g.read(2)
rescue RangeError => e
  p [e.class, e.message]
end
f.close
g.close
File.delete(path)
