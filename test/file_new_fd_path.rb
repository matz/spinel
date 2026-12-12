# File.new(fd [, mode] [, path:, autoclose:]): a handle on the descriptor,
# named by path: (it raised TypeError, the fd taken for a path).
require "tmpdir"
path = File.join(Dir.tmpdir, "spinel_file_new_fd_#{Process.pid}")
f = File.open(path, "w+")
g = File.new(f.fileno, "w+", path: "dir/", autoclose: false)
p g.class, g.path, g
g.write("hi"); g.flush
f.rewind
p f.read
h = File.new(f.fileno, "r", path: "named", autoclose: false)
p h.path
f.close
File.unlink(path)
# path: is a snapshot; mode: as a keyword; autoclose: by Ruby truth; a named
# handle is a File (size)
path = File.join(Dir.tmpdir, "spinel_file_new_fd2_#{Process.pid}")
File.write(path, "abc")
f = File.open(path, "r+")
s = String.new("kept")
g = File.new(f.fileno, mode: "r", path: s, autoclose: false)
s.replace("x")
p g.path, g.size, g.read
begin
  g.write("no")
  g.flush
  p :wrote
rescue IOError => e
  p e.class
end
g.close
p f.closed?
f.close
File.unlink(path)
