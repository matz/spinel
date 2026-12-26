# IO::SEEK_DATA and IO::SEEK_HOLE beside a module with a constant of the same name, on a class value, in a namespace
# with an IO of its own, and as IO#seek's whence.
require "tmpdir"
module M
  SEEK_DATA = "custom"
end
class File
  include M
end
class IO
  def self.data = SEEK_DATA
end
p IO.data == IO::SEEK_DATA, File::SEEK_DATA, defined?(IO::SEEK_DATA), IO::SEEK_DATA == IO::SEEK_HOLE

def asked(k) = [defined?(k::SEEK_HOLE), k.const_defined?(:SEEK_HOLE), k.const_get(:SEEK_HOLE) == IO::SEEK_HOLE]
p asked(IO), asked(File)

module Own
  module IO
  end
  p defined?(IO::SEEK_DATA)
end

path = File.join(Dir.tmpdir, "spinel_seek_constants_#{Process.pid}")
File.write(path, "abcdef")
File.open(path) do |f|
  [IO::SEEK_DATA, :DATA, IO::SEEK_HOLE, :HOLE, 9].each do |whence|
    f.seek(1, whence)
    p f.pos
  rescue SystemCallError => e
    p e.class
  end
end
File.open(path) { |f| p f.sysseek(1, IO::SEEK_DATA) }
File.delete(path)

# a class known only at run time
p $stdout.class.const_defined?(:SEEK_DATA), 1.class.const_defined?(:SEEK_DATA)
