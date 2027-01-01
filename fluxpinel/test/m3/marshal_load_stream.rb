# Marshal.load(io) reads one dump and leaves what follows it in the stream
# (the parallel gem sends its jobs so, over pipes that stay open)
require "stringio"
Pt = Struct.new(:x, :y)
class Obj
  attr_accessor :a, :me
end
class UM
  attr_accessor :d
  def marshal_dump = [@d, 1]
  def marshal_load(a)
    @d = a
  end
end
class SubS < String; end

r, w = IO.pipe
r.binmode
w.binmode
o = Obj.new
o.a = [1, nil]
o.me = o
um = UM.new
um.d = { k: 1 }
dflt = Hash.new(7)
dflt[:z] = 0
[nil, true, false, 0, 5, -5, 122, 123, -123, -124, 255, 256, -256, -257, 65_536, 2**30, -2**30, 2**40, -2**70, 1.5, Float::INFINITY,
 "text", "bin\xff".b, "", :sym, :"sÿm", [], [[1, [2]], "a", :sym, :sym], { "a" => { b: 1..3 } }, dflt, Pt.new(1, "two"),
 String, Comparable, 3r, 2i, "x" * 70_000, (1..300).to_a, SubS.new("sub")].each do |v|
  th = Thread.new { Marshal.dump(v, w) }
  got = Marshal.load(r)
  th.join
  puts "#{v.inspect[0, 40]} #{got == v} #{got.class}"
end
Marshal.dump(o, w)
Marshal.dump(um, w)
got = Marshal.load(r)
p got.a, got.me.equal?(got)
p Marshal.load(r).d
w << "rest"
w.close
p r.read
begin
  Marshal.load(r)
rescue => e
  puts "#{e.class}: #{e.message}"
end

s = StringIO.new(Marshal.dump([1, 2]) + Marshal.dump("b") + "tail")
p Marshal.load(s), Marshal.load(s), s.read
s = StringIO.new(Marshal.dump("abcdef")[0, 8])
begin
  Marshal.load(s)
rescue => e
  puts "#{e.class}: #{e.message}"
end
[5, nil, Object.new].each do |bad|
  Marshal.load(bad)
rescue => e
  puts "#{e.class}: #{e.message}"
end
c = Object.new
def c.to_str = Marshal.dump(:from_to_str)
p Marshal.load(c)
p Marshal.load(StringIO.new(Marshal.dump([1, "a"])), ->(v) { v.is_a?(Integer) ? v + 1 : v })
p Marshal.restore(StringIO.new(Marshal.dump(["s"])), freeze: true).first.frozen?

r, w = IO.pipe
begin
  r.timeout = 0.02
  Marshal.load(r)
rescue IO::TimeoutError => e
  p e.class
ensure
  r.close
  w.close
end

class DelegatingStream
  attr_reader :binmode_called
  def initialize(data)
    @bytes = data.bytes
    @pos = 0
    @binmode_called = false
  end
  def respond_to?(name, include_all = false)
    name == :getbyte || name == :read || name == :binmode || super
  end
  def method_missing(name, *args)
    case name
    when :getbyte
      b = @bytes[@pos]
      @pos += 1 if b
      b
    when :read
      n = args[0]
      chunk = @bytes[@pos, n]
      @pos += chunk.length if chunk
      chunk && !chunk.empty? ? chunk.pack("C*") : nil
    when :binmode
      @binmode_called = true
      self
    else
      super
    end
  end
end
ds = DelegatingStream.new(Marshal.dump([1, "hi", :ok]))
p [Marshal.load(ds), ds.binmode_called]

class PrivateStream
  def initialize(data)
    @bytes = data.bytes
    @pos = 0
  end
  private
  def getbyte
    b = @bytes[@pos]
    @pos += 1 if b
    b
  end
  def read(n)
    chunk = @bytes[@pos, n]
    @pos += chunk.length if chunk
    chunk && !chunk.empty? ? chunk.pack("C*") : nil
  end
end
begin
  Marshal.load(PrivateStream.new(Marshal.dump(42)))
rescue => e
  puts "#{e.class}: #{e.message}"
end
