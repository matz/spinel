# IO#seek takes its whence as a Symbol (:SET, :CUR, :END) as well as an
# Integer, on a typed File and a boxed one; another Symbol is the
# conversion TypeError, and a whence that names no position EINVAL.
path = "#{ENV.fetch("TMPDIR", "/tmp")}/spinel_io_seek_whence_#{Process.pid}.txt"
File.binwrite(path, "abcdef")
f = File.open(path)
f.read(1); f.seek(1, :CUR); p f.read(1)
f.seek(-1, :END); p f.read
f.seek(2, :SET); p f.read(1)
g = [f, 1][0]
g.seek(1, :SET); p g.read(1)
w = :CUR
f.seek(0, w); p f.read(1)
begin; f.seek(0, :FOO); rescue => e; p e.class, e.message.sub(path, "f"); end
begin; f.seek(0, 9); rescue => e; p e.class, e.message.sub(path, "f"); end
f.close
File.delete(path)
