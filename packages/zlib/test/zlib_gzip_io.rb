# GzipReader's IO surface over a StringIO (gets/getc/getbyte/each_*,
# readline, readpartial, ungetc/ungetbyte, pos, lineno, rewind, eof) and its
# header fields; GzipWriter's mtime/orig_name/comment, level, crc, pos,
# puts/printf/putc and finish.
require "zlib"
require "stringio"

io = StringIO.new(+"")
gz = Zlib::GzipWriter.new(io, Zlib::BEST_COMPRESSION)
gz.mtime = Time.at(1_000_000)
gz.orig_name = "notes.txt"
gz.comment = "two lines"
gz.puts "first line"
gz.printf("%s %03d\n", "second", 7)
gz.putc "!"
gz << "\npara one\n\n\npara two\n"
p gz.pos, gz.crc, gz.level, gz.os_code, gz.mtime.to_i
begin
  gz.comment = "late"
rescue Zlib::GzipFile::Error => e
  puts "GzipFile::Error: #{e.message}"
end
p gz.finish.equal?(io), gz.closed?
bytes = io.string
p bytes.bytes[0, 10]

r = Zlib::GzipReader.new(StringIO.new(bytes))
p r.mtime.to_i, r.orig_name, r.comment, r.os_code, r.level
p r.gets, r.lineno, r.pos
p r.getc, r.getbyte, r.readchar, r.pos
r.ungetc("se")
p r.pos, r.gets
r.ungetbyte(0x21)
p r.readline
p r.gets(""), r.gets(""), r.gets, r.eof?
r.rewind
p r.pos, r.lineno, r.readpartial(5), r.read(3)
r.rewind
p r.readlines.length
r.rewind
n = 0
r.each_byte { n += 1 }
p n
r.rewind
chars = []
r.each_char { |c| chars << c }
p chars.length, chars.first(3)
r.rewind
r.each_line { |l| print l.upcase if l.start_with?("f") }
begin
  r.readline
rescue EOFError
  puts "EOFError"
end
p r.finish.class

# without a block, an Enumerator; after close, the stream's fields raise
r2 = Zlib::GzipReader.new(StringIO.new(bytes))
p r2.each_byte.first(3), r2.each_char.first(2), r2.each.first(1)
w2 = Zlib::GzipWriter.new(StringIO.new(+""))
w2.comment = "c"
w2.close
begin
  w2.comment
rescue Zlib::GzipFile::Error => e
  puts "GzipFile::Error: #{e.message}"
end
p w2.closed?

# CRuby's constructor options are taken; read with a buffer fills it
r3 = Zlib::GzipReader.new(StringIO.new(bytes), external_encoding: Encoding::UTF_8)
buf = +"old"
p r3.read(5, buf), buf
w3 = Zlib::GzipWriter.new(StringIO.new(+""), Zlib::BEST_SPEED, nil, external_encoding: Encoding::UTF_8)
p w3.level

# edge cases: readpartial(0) at EOF, an Integer ungetc is one byte, a
# broken UTF-8 lead byte reads alone, paragraph mode counts the newlines it
# skips, header fields end at NUL, putc of a String writes one byte, sync
# sticks, finish then close is a no-op, a second finish raises
gz4 = Zlib::GzipWriter.new(io4 = StringIO.new(+""))
gz4.comment = "note\0junk"
gz4.sync = true
p gz4.comment, gz4.sync
gz4.write("\nA\n\n\nB\xE2AB".b)
gz4.putc("é")
gz4.finish
p gz4.close
begin
  gz4.finish
rescue Zlib::GzipFile::Error => e
  puts "GzipFile::Error: #{e.message}"
end
r4 = Zlib::GzipReader.new(StringIO.new(io4.string))
p r4.comment
p r4.gets(""), r4.pos
p r4.getc, r4.getc, r4.getc.bytes
p r4.readpartial(1).bytes
r4.ungetc(0x41)
p r4.pos, r4.read.bytes
p r4.readpartial(0)
r4.finish
begin
  r4.pos
rescue Zlib::GzipFile::Error => e
  puts "GzipFile::Error: #{e.message}"
end
# rewind goes back to where the member starts in the IO
pre = StringIO.new(+"PREFIX" + io4.string)
pre.read(6)
r5 = Zlib::GzipReader.new(pre)
r5.read(2)
r5.rewind
p r5.read(3)

# getc: only well-formed UTF-8 is one character (no overlong, surrogate or
# past-U+10FFFF sequences); readpartial clears its buffer at EOF
io6 = StringIO.new(+"")
w6 = Zlib::GzipWriter.new(io6)
w6.write("\xE0\x80\x80\xED\xA0\x80\xF4\x90\x80\x80\xC0\x80\xE2\x82\xAC\xF0\x9F\x98\x80".b)
w6.finish
r6 = Zlib::GzipReader.new(StringIO.new(io6.string), external_encoding: Encoding::UTF_8)
chars = []
while (c = r6.getc)
  chars << c.bytes.length
end
p chars
buf6 = +"stale"
begin
  r6.readpartial(1, buf6)
rescue EOFError
  p buf6
end
