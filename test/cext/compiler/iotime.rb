require_relative "iotime"
reader, writer = IO.pipe
p IOTimeout.read(reader)
p IOTimeout.set(reader, 0.25).equal?(reader)
p reader.timeout
reader.timeout = 3
p IOTimeout.read(reader)
[0, -1, "bad", 1r / 4, false, nil].each do |value|
  begin
    p IOTimeout.set(reader, value).equal?(reader)
  rescue TypeError, ArgumentError => e
    p e.message
  end
  GC.start
  p IOTimeout.read(reader)
end
IOTimeout.set(reader, 0.005)
begin
  reader.read(1)
rescue IO::TimeoutError => e
  p e.class
end
IOTimeout.set(reader, nil)
reader.close
writer.close
p IOTimeout.read(reader)
begin
  p IOTimeout.set(reader, 1).equal?(reader)
rescue IOError => e
  p e.message
end
[File.stat("."), File.lstat("."), STDIN.stat].each do |s|
  begin
    IOTimeout.read(s)
  rescue IOError => e
    p [e.class, e.message]
  end
  begin
    IOTimeout.set(s, 1)
  rescue IOError => e
    p [e.class, e.message]
  end
end
