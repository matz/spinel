# The FileTest predicates, link and mode changes, fnmatch, each_entry,
# opendir, mountpoint?, sub and === -- each File's / Dir's answer for the path.
require "pathname"

root = Pathname.new("/tmp/spinel_pn_ops_#{Process.pid}")
root.rmtree if root.exist?
root.mkpath
f = root + "data.txt"
f.write("hello world\n")

# (grpowned? is the platform's: a file's group is among the process's groups on
#  Linux, not always on macOS; the Pathname answer is compared with File's)
p f.size?, (root + "none").size?, f.owned?, f.grpowned? == File.grpowned?(f.to_s)
p f.pipe?, f.socket?, f.blockdev?, f.chardev?, Pathname.new("/dev/null").chardev?
p f.setuid?, f.setgid?, f.sticky?
f.chmod(0644)
p f.stat.mode & 0777, f.world_readable?, f.world_writable?
p f.readable_real?, f.writable_real?, f.executable_real?
f.chmod(0600)
p f.world_readable?
# a filesystem without birth times raises NotImplementedError (not a
# StandardError, so it needs its own rescue): either answer prints true
ok = begin
  f.birthtime.is_a?(Time)
rescue NotImplementedError
  true
end
p ok

f.truncate(5)
p f.read
t = Time.at(1_000_000_000)
f.utime(t, t)
p f.mtime.to_i

ln = root + "hard.txt"
ln.make_link(f)
p ln.read, ln.stat.nlink
sl = root + "soft.txt"
sl.make_symlink(f)
p sl.symlink?, sl.readlink.to_s == f.to_s, sl.readlink.class

p f.fnmatch("*.txt"), f.fnmatch?("*.rb"), Pathname.new("a/b").fnmatch("a/*")
names = []
root.each_entry { |e| names << e.to_s }
p names.sort
p root.opendir { |d| d.children.sort }
d = root.opendir
p d.class, d.children.sort.length
d.close
p root.each_entry.map(&:to_s).sort.length

p Pathname.new("/").mountpoint?, root.mountpoint?
p f.sub(/data/, "info").basename.to_s, f.sub(/\.txt\z/) { |m| m.upcase }.basename.to_s
p Pathname.new("x") === Pathname.new("x"), Pathname.new("x") === "x"

begin
  f.sub(/data/)
rescue ArgumentError => e
  puts "ArgumentError"
end
p f.chown(nil, f.stat.gid)

root.rmtree
p root.exist?
