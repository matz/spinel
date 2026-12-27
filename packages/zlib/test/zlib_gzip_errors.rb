require "zlib"
require "stringio"
# the errors of a gzip member are classes of Zlib::GzipFile
def try(label)
  puts "#{label}: #{yield}"
rescue Zlib::GzipFile::Error => e
  puts "#{label}: #{e.class}: #{e.message}"
end
gz = Zlib.gzip("hello world" * 10)
crc = gz.dup
crc.setbyte(-6, crc.getbyte(-6) ^ 1)
size = gz.dup
size.setbyte(-1, 9)
kind = gz.dup
kind.setbyte(2, 3)
try("whole") { Zlib.gunzip(gz).size }
try("crc") { Zlib.gunzip(crc) }
try("length") { Zlib.gunzip(size) }
try("method") { Zlib.gunzip(kind) }
try("junk") { Zlib.gunzip("junkjunkjunk") }
[0, 9, 10, 14].each { |n| try("first #{n}") { Zlib.gunzip(gz.byteslice(0, n)) } }
[1, 5, 8, 9].each { |n| try("without #{n}") { Zlib.gunzip(gz.byteslice(0, gz.bytesize - n)) } }
[0, 9, 10].each { |n| try("reader #{n}") { Zlib::GzipReader.new(StringIO.new(gz.byteslice(0, n))).read } }
p [Zlib::GzipFile::NoFooter, Zlib::GzipFile::CRCError, Zlib::GzipFile::LengthError].map(&:superclass).uniq
p Zlib::GzipFile::Error.superclass
# zlib's own errors from a stream, and those of GzipFile from a reader
require "stringio"
def entry(name)
  yield
  puts "#{name} none"
rescue Zlib::Error => e
  puts "#{name} #{e.class}: #{e.message}"
end
member = Zlib.gzip("hello hello hello")
flip = ->(i) { member.dup.tap { |s| s.setbyte(i, s.getbyte(i) ^ 1) } }
{ crc: flip.(-8), length: flip.(-4), footer: member[0...-8], cut: member[0...-3], body: member[0...14], magic: flip.(1), method: flip.(2) }.each do |name, s|
  entry("#{name} 31") { z = Zlib::Inflate.new(31); z.inflate(s); z.finish }
  entry("#{name} 47") { z = Zlib::Inflate.new(47); z.inflate(s); z.finish }
  entry("#{name} gunzip") { Zlib.gunzip(s) }
  entry("#{name} wrap") { Zlib::GzipReader.wrap(StringIO.new(s)) { |r| r.read } }
  entry("#{name} zcat") { Zlib::GzipReader.zcat(StringIO.new(s)) }
end
