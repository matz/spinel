# File.chown / File#chown leave an id as it is when it is nil -- a literal,
# or one a variable or parameter holds (only the literal used to map to -1;
# a nil arriving in a variable raised TypeError).
path = "/tmp/spinel_chown_nil_#{Process.pid}"
File.write(path, "x")
gid = File.stat(path).gid
uid = nil
p File.chown(uid, gid, path)
def keep_owner(owner, group, file) = File.chown(owner, group, file)
p keep_owner(nil, gid, path), keep_owner(Process.uid, nil, path)
File.open(path) do |f|
  o = nil
  p f.chown(o, gid)
end
p File.stat(path).gid == gid
File.delete(path)
