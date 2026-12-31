require_relative "iomode"
r, w = IO.pipe
p StreamMode.binary(w).equal?(w)
p w.binmode?
p w.external_encoding
w.write("é\né\n")
w.close
p StreamMode.binary(r).equal?(r)
p r.binmode?
p r.external_encoding.name
p r.gets.encoding.name
p StreamMode.raw(r).equal?(r)
p r.external_encoding.name
p r.gets.encoding.name
r.close
begin
  StreamMode.raw(r)
rescue IOError => e
  p e.message
end
a, b = IO.pipe
a.set_encoding("UTF-8")
StreamMode.binary(a)
p a.external_encoding.name
a.freeze
begin
  StreamMode.raw(a)
rescue FrozenError => e
  p e.class
end
a.close
b.close
reader, writer = IO.pipe
reader.set_encoding("US-ASCII")
StreamMode.binary(reader)
p reader.external_encoding.name
StreamMode.raw(reader)
StreamMode.binary(reader)
p reader.external_encoding.name
reader.close
writer.close
[File.stat("."), File.lstat("."), STDIN.stat].each do |s|
  begin
    StreamMode.binary(s)
  rescue IOError => e
    p [e.class, e.message]
  end
  begin
    StreamMode.raw(s)
  rescue IOError => e
    p [e.class, e.message]
  end
end
