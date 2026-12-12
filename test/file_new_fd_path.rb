# File.new(fd [, mode] [, path:, autoclose:]): a handle on the descriptor,
# named by path: (it raised TypeError, the fd taken for a path).
path = "/tmp/spinel_file_new_fd_#{Process.pid}"
f = File.open(path, "w+")
g = File.new(f.fileno, "w+", path: "/tmp/", autoclose: false)
p g.class, g.path, g
g.write("hi"); g.flush
f.rewind
p f.read
h = File.new(f.fileno, "r", path: "named", autoclose: false)
p h.path
f.close
File.unlink(path)
