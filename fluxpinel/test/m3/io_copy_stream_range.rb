# IO.copy_stream with a length and an offset, between paths, Files, StringIOs
# and objects of the program, and from File, which inherits it from IO.
require "stringio"
require "tmpdir"

class Source
  attr_reader :asked

  def initialize(text)
    @text = text
    @asked = []
  end

  def read(n, buffer)
    @asked << n
    part = @text.slice!(0, n)
    buffer.replace(part) unless part.empty?
  end
end

class Parts
  def initialize(*parts) = @parts = parts
  def readpartial(_n, buffer) = buffer.replace(@parts.shift || raise(EOFError))
end

class Unfilled
  def read(_n, _buffer) = "not used"
end

class Sink
  attr_reader :got

  def write(text)
    (@got ||= []) << text.dup
    text.bytesize
  end
end

class Failing
  def write(_text) = raise("no room")
end

def show(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

Dir.mktmpdir do |dir|
  a = File.join(dir, "a")
  b = File.join(dir, "b")
  File.write(a, "0123456789")
  show("paths") { [IO.copy_stream(a, b, 3, 4), File.read(b)] }
  show("File.copy_stream") { [File.copy_stream(a, b, 2, 1), File.read(b)] }
  show("nil length") { [IO.copy_stream(a, b, nil, 7), File.read(b)] }
  show("path to object") { [IO.copy_stream(a, sink = Sink.new, 3, 4), sink.got] }
  show("object to path") { [IO.copy_stream(Source.new(+"abcdef"), b, 3), File.read(b)] }
  show("offset keeps pos") { File.open(a) { |f| [IO.copy_stream(f, sink = Sink.new, 3, 4), sink.got, f.pos] } }
  show("no offset moves pos") { File.open(a) { |f| f.read(2) && [IO.copy_stream(f, io = StringIO.new, 3), io.string, f.pos] } }
  show("read sizes") { [IO.copy_stream(source = Source.new(+"abcdef"), Sink.new, 40), source.asked] }
  show("no length") { [IO.copy_stream(source = Source.new(+"abcdef"), Sink.new), source.asked] }
  show("zero") { [IO.copy_stream(source = Source.new(+"abc"), Sink.new, 0), source.asked] }
  show("readpartial") { [IO.copy_stream(Parts.new("ab", "cd"), sink = Sink.new), sink.got] }
  show("buffer left empty") { IO.copy_stream(Unfilled.new, Sink.new, 4) }
  show("NUL bytes") { [IO.copy_stream(Source.new("a\0b\xFFc".b), sink = Sink.new, 4), sink.got] }
  show("offset of an object") { IO.copy_stream(StringIO.new("abc"), Sink.new, 2, 1) }
  show("write that raises") { IO.copy_stream(a, Failing.new, 2) }
  show("no read") { IO.copy_stream(3, b, 2) }
  show("no write") { IO.copy_stream(a, 3, 2) }
  show("directory") { IO.copy_stream(dir, b, 5) }
  show("write-only source") { File.open(b, "w") { |f| IO.copy_stream(f, a, 2) } }

  reader, writer = IO.pipe
  thread = Thread.new do
    sleep 0.05
    writer << "hello"
    writer.close
  end
  show("waits for a Thread") { [IO.copy_stream(reader, io = StringIO.new, 9), io.string] }
  thread.join
end
p File.pipe.each(&:close).size, File.select([], [], [], 0), File.respond_to?(:copy_stream)
