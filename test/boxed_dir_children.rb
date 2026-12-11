# A Dir read out of a container answers children from its row, and
# entries as the Enumerable it is, as a typed Dir does; the box raised
# NoMethodError. Either leaves the cursor at the end, as CRuby does: a read
# after answers nil.
require "tmpdir"
dir = File.join(Dir.tmpdir, "spinel_boxed_dir_children_#{Process.pid}")
Dir.mkdir(dir)
File.write(File.join(dir, "b.txt"), "b")
File.write(File.join(dir, "a.txt"), "a")
d = [Dir.open(dir), 0][0]
p d.children.sort
p d.children.size
p d.entries.sort
d.close
e = [Dir.new(dir), "x"].first
p e.children.size
e.close
t = Dir.new(dir)
t.read
t.entries
p t.read
t.rewind
b = [t, 1][0]
b.children
p t.read
t.close
File.delete(File.join(dir, "a.txt"))
File.delete(File.join(dir, "b.txt"))
Dir.rmdir(dir)
