require_relative "marshalc"

class Sink
  def binmode
    @binary = true
  end

  def write(bytes)
    p @binary
    p bytes.bytes
    bytes.bytesize
  end
end

bytes = MarshalC.dump([1, :word, "a\0b"], nil)
p bytes.encoding.to_s
p bytes.bytes
port = Sink.new
p MarshalC.dump({a: 4}, port).equal?(port)
begin
  MarshalC.dump(1, Object.new)
rescue TypeError => e
  p e.message
end

class Writer
  def write(bytes)
    GC.start
    p bytes.encoding.to_s
    raise "write failed"
  end
end

begin
  MarshalC.dump(42, Writer.new)
rescue RuntimeError => e
  p e.message
end
shared = ["one"]
p MarshalC.dump([shared, shared], nil).bytes

p MarshalC.load(bytes)
copy = MarshalC.load(MarshalC.dump([shared, shared], nil))
p copy[0].equal?(copy[1])
reader, writer = IO.pipe
writer.write(MarshalC.dump(42, nil) + MarshalC.dump(:second, nil))
writer.close
p MarshalC.load(reader)
p MarshalC.load(reader)
reader.close
begin
  MarshalC.load("")
rescue ArgumentError => e
  p e.message
end

class Loaded
  attr_reader :x
end
loaded = MarshalC.load("\x04\x08o:\x0bLoaded\x06:\x07@xi\x0c")
p [loaded.class.name, loaded.x]

# the port is checked before the object's hooks run
class Hooked
  def marshal_dump
    puts "hook"
    1
  end
  def marshal_load(v) = v
end
begin
  MarshalC.dump(Hooked.new, Object.new)
rescue TypeError => e
  p e.message
end
