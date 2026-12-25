# The rest of what the functions and streams check: the start value beside nil
# data, a strategy, and conversions that are private or answer something else.
require "zlib"
require "stringio"
class Hidden
  private def to_str = "abc"
  private def to_int = 9
end
class Same
  def to_str = "abc"
  def ==(other) = true
end
class Blank
  def to_str = BasicObject.new
end
class Text
  def to_str = "abc"
end
def try
  p yield
rescue Zlib::Error, TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end
try { Zlib.crc32(nil, 1 << 70) }
try { Zlib.adler32(nil, 1 << 70) }
try { Zlib.crc32(nil, "x") }
try { Zlib.adler32(nil, "x") }
try { Zlib.inflate(Zlib.deflate(Hidden.new, Hidden.new)) }
try { Zlib.inflate(Zlib.deflate(Same.new)) }
try { Zlib.deflate(Blank.new) }
try { Zlib.gunzip(Zlib.gzip(Text.new)) }
try { Zlib.gzip(nil) }
try { Zlib.gzip(5) }
["x", 9, -1, nil, 1.5].each do |s|
  try { Zlib::GzipWriter.new(StringIO.new(+""), 6, s).class }
  try { Zlib.gunzip(Zlib.gzip("a", strategy: s)) }
end
["x", 9, -1].each { |s| try { Zlib::Deflate.new.params(6, s) } }
