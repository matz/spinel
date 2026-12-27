# The streams are ZStreams and the gzip files are GzipFiles, which is no
# error class, and a GzipReader is Enumerable over its lines.
require "zlib"
require "stringio"
[Zlib::Inflate, Zlib::Deflate, Zlib::GzipReader, Zlib::GzipWriter].each do |c|
  p [c, c.superclass, c.superclass.superclass]
end
p Zlib::GzipFile::Error.superclass
[Zlib::ZStream, Zlib::GzipFile].each do |c|
  c.new
rescue TypeError => e
  puts e.message
end
def rd(s = "line1\nline2\nline3") = Zlib::GzipReader.new(StringIO.new(Zlib.gzip(s)))
def kind(x)
  case x
  when Zlib::ZStream then "stream"
  when Zlib::GzipFile then "file"
  when Exception then "error"
  end
end
p [Zlib::Inflate.new, Zlib::Deflate.new, rd, Zlib::GzipWriter.new(StringIO.new(+"")), Zlib::DataError.new].map { |x| kind(x) }
begin
  raise Zlib::GzipFile::Error, "x"
rescue Zlib::Error => e
  p e
end
p rd.is_a?(Enumerable)
p rd.map(&:chomp), rd.to_a, rd.first, rd.first(2)
p rd.each_with_index.map { |l, i| "#{i}#{l}" }
p rd.select { |l| l =~ /2/ }, rd.find { |l| l =~ /2/ }, rd.include?("line1\n")
p rd.count, rd.sort, rd.min_by(&:size), rd.each_slice(2).to_a
p rd.lazy.map(&:chomp).first(1)
p rd.each_with_object([]) { |l, a| a << l.size }
p rd.reduce(:+), rd.inject { |a, b| a + b }, rd.zip([1, 2, 3])
r = rd
p r.first, r.gets, r.lineno
p r.map { |l| l }, r.to_a, r.eof?
