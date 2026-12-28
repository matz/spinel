# Brace globs with trailing slashes join the remaining components and
# directory slash into a buffer, and Dir.entries / Dir.children copy each
# directory entry name with the requested encoding.
require "tmpdir"

dir = File.join(Dir.tmpdir, "spinel_glob_brace_bin_#{Process.pid}")
Dir.mkdir(dir)
Dir.mkdir(File.join(dir, "a"))
Dir.mkdir(File.join(dir, "b"))
Dir.mkdir(File.join(dir, "a", "nest"))
Dir.mkdir(File.join(dir, "b", "nest"))
Dir.mkdir(File.join(dir, "sub"))
Dir.mkdir(File.join(dir, "sub", "x"))
Dir.mkdir(File.join(dir, "sub", "y"))
Dir.mkdir(File.join(dir, "sub", "x", "p"))
Dir.mkdir(File.join(dir, "sub", "y", "q"))
File.write(File.join(dir, "f"), "file")
File.write(File.join(dir, "a", "leaf"), "leaf")

Dir.chdir(dir) do
  p Dir.glob("{a,b}/").sort
  p Dir.glob("{a,b,f}/").sort
  p Dir.glob("{a,b}/nest/").sort
  p Dir.glob("{a,b}/{nest,leaf}").sort
  p Dir.glob("sub/{x,y}/").sort
  p Dir.glob("sub/{x,y}/{p,q}/").sort
end

ents = Dir.entries(dir).sort
p ents
p ents.all? { |s| s.encoding == Encoding::UTF_8 }

bin_ents = Dir.entries(dir, encoding: Encoding::BINARY).sort
p bin_ents.map { |s| s.encode("UTF-8") }
p bin_ents.all? { |s| s.encoding == Encoding::BINARY }

bin_kids = Dir.children(dir, encoding: Encoding::BINARY).sort
p bin_kids.map { |s| s.encode("UTF-8") }
p bin_kids.all? { |s| s.encoding == Encoding::BINARY }

File.delete(File.join(dir, "a", "leaf"))
File.delete(File.join(dir, "f"))
Dir.rmdir(File.join(dir, "sub", "y", "q"))
Dir.rmdir(File.join(dir, "sub", "x", "p"))
Dir.rmdir(File.join(dir, "sub", "y"))
Dir.rmdir(File.join(dir, "sub", "x"))
Dir.rmdir(File.join(dir, "sub"))
Dir.rmdir(File.join(dir, "b", "nest"))
Dir.rmdir(File.join(dir, "a", "nest"))
Dir.rmdir(File.join(dir, "b"))
Dir.rmdir(File.join(dir, "a"))
Dir.rmdir(dir)
