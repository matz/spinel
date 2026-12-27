# What a stream is handed is converted and checked as CRuby does it: a value
# that is no String, or a level or a window out of zlib's range, is refused.
require "zlib"
require "stringio"
class Text
  def to_str = "abc"
end
def try
  p yield
rescue Zlib::Error, TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end
try { Zlib::Deflate.new << 5 }
try { Zlib::Deflate.new.deflate(5) }
try { Zlib::Deflate.new.deflate(:a, Zlib::FINISH) }
try { Zlib::Deflate.new.set_dictionary(5) }
try { Zlib::Inflate.new << 5 }
try { Zlib::Inflate.new.inflate(5) }
try { Zlib::Deflate.deflate(nil) }
try { Zlib::Inflate.inflate(nil) }
try { Zlib.gunzip(nil) }
try { Zlib.inflate(Zlib::Deflate.new.deflate(Text.new, Zlib::FINISH)) }
[10, -2, "1", nil, 9.5].each { |l| try { Zlib.inflate(Zlib.deflate("abc", l)) } }
try { Zlib.gzip("a", level: 10) }
try { Zlib::Deflate.new(20) }
try { Zlib::Deflate.new(9, nil, nil, nil).deflate("a", Zlib::FINISH) }
try { Zlib::Deflate.new(9, 15, 10) }
try { Zlib::Deflate.new(9, 15, 8, 9) }
try { Zlib::Deflate.new(9, 15, 8, "x") }
try { Zlib::GzipWriter.new(StringIO.new(+""), 10) }
[99, 48, 7, -7, "x"].each { |w| try { Zlib::Inflate.new(w) } }
try { Zlib::Inflate.new(nil).inflate(Zlib.deflate("a")) }
try { Zlib::Inflate.new(16).inflate(Zlib.gzip("a")) }
try { [Zlib.crc32(nil), Zlib.crc32("abc", nil), Zlib.crc32("abc", 1.9), Zlib.crc32(nil, 7)] }
try { [Zlib.adler32(nil), Zlib.adler32("abc", nil), Zlib.adler32(nil, 7)] }
try { Zlib.crc32("abc", "x") }
