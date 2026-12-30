# File.open with flags: keeps the "b" and the encoding of its mode, in a
# program that converts nothing.
require "tmpdir"
PATH = File.join(Dir.tmpdir, "spinel_io_encoding_flags_#{$$}")
File.write(PATH, "héy\n")
def state(f)
  r = [f.read.b, f.external_encoding]
  f.close
  r
end
p state(File.open(PATH, "r:US-ASCII", flags: File::NONBLOCK))
p state(File.open(PATH, "r:BINARY", flags: File::NONBLOCK))
p state(File.open(PATH, "rb", flags: File::NONBLOCK))
p state(File.open(PATH, "rb:UTF-8", flags: File::NONBLOCK))
p state(File.open(PATH, "r", flags: File::NONBLOCK, encoding: "US-ASCII"))
p state(File.open(PATH, File::RDWR, encoding: "US-ASCII"))
p state(File.open(PATH, flags: File::NONBLOCK))
extra = File::EXCL
begin
  File.new(PATH, File::WRONLY | File::CREAT, 0o600, flags: extra).close
rescue SystemCallError => e
  p e.class
end
modes = { str: "w", int: File::RDONLY }
begin
  File.open(PATH, modes[:str], flags: extra).close
rescue SystemCallError => e
  p e.class
end
begin
  File.open(PATH, flags: "bad").close
rescue TypeError => e
  p e.class
end
begin
  File.open(PATH, "w", flags: File::EXCL) { |f| f.write("no") }
rescue SystemCallError => e
  p e.class
end
p File.read(PATH)
File.delete(PATH)
