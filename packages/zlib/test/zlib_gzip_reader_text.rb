# What GzipReader reads as a character, a line or the whole is text in its
# external encoding, UTF-8 by default. A read of so many bytes is binary.
require "zlib"
require "stringio"
def reader(text, **opts) = Zlib::GzipReader.new(StringIO.new(Zlib.gzip(text)), **opts)
TEXT = "é1\n日本語\nü"
p reader(TEXT).read, reader(TEXT).gets, reader(TEXT).readlines(TEXT[-1])
p reader(TEXT).each_line.to_a
reader(TEXT).each { |l| p l, l.encoding }
p reader(TEXT).each_char.to_a
r = reader(TEXT)
p r.getc, r.pos, r.readchar, r.read(3), r.read(3).encoding
p reader(TEXT).readpartial(3)
p reader(TEXT).gets("本"), reader(TEXT).gets(1), reader("日本語").gets(4)
r = reader("é\nü")
r.ungetc("日")
p r.read
buf = +""
reader(TEXT).read(2, buf)
p buf, buf.encoding
p reader(TEXT).external_encoding
b = reader(TEXT, external_encoding: Encoding::BINARY)
p b.external_encoding, b.getc, b.gets
p reader(TEXT, external_encoding: "UTF-8").gets
p reader("a\xffb").each_char.to_a
p reader("été").read == "été", { reader("clé").read => 1 }["clé"]
begin
  reader(TEXT, external_encoding: "nope")
rescue ArgumentError => e
  puts e.message
end
