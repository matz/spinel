# File.world_readable? / world_writable? answer nil where others may not
# read / write the file: returned from a method, that nil is nil, as
# File.size?'s is (they were typed Integer, and the nil raised TypeError).
def wr(path) = File.world_readable?(path)
def ww(path) = File.world_writable?(path)
def sq(path) = File.size?(path)

path = "/tmp/spinel_world_pred_#{Process.pid}"
File.write(path, "x")
File.chmod(0644, path)
p wr(path), ww(path), sq(path)
File.chmod(0600, path)
p wr(path), FileTest.world_readable?(path)
p sq(path + ".missing"), wr(path + ".missing")
File.delete(path)
