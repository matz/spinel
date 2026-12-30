require_relative "fileopen"
require "tmpdir"

class PathValue
  def initialize(name) = @name = name
  def to_path = @name
end
path = File.join(Dir.tmpdir, "spinel-open-#{Process.pid}-é")
begin
  name = path.dup
  f = FileHandles.open(name, "w+")
  name.replace("changed")
  GC.start
  p f.path == path
  p f.class
  p f.write("a\0é")
  f.rewind
  p f.read.bytes
  f.close
  b = FileHandles.bytes(path)
  GC.start
  p b.binmode?
  p b.path.bytes == path.bytes
  p b.path.encoding.name
  p b.read.bytes
  b.close
  begin
    wrapped = FileHandles.open(PathValue.new(path), "r")
    p wrapped.read.bytes
    wrapped.close
  rescue TypeError => e
    p e.message
  end
  begin
    FileHandles.open(path + "\0", "r")
  rescue ArgumentError => e
    p e.class
  end
ensure
  File.delete(path) if File.exist?(path)
end
begin
  FileHandles.open(path, "r")
rescue Errno::ENOENT => e
  p e.class
end
