# An open File or a Dir given where a path goes: CRuby asks it for its path
# (File#to_path, Dir#to_path). A slot that may be nil raises for nil, and a
# pipe has no path.
require "tmpdir"
Dir.mkdir(dir = "#{Dir.tmpdir}/spinel_file_object_as_path_#{Process.pid}")
path = "#{dir}/a.txt"
File.write(path, "one\ntwo\n")
f = File.open(path)
d = Dir.new(dir)

p File.read(f), File.readlines(f), File.foreach(f).to_a, File.binread(f), IO.read(f)
p File.basename(f), File.extname(f), File.dirname(f) == dir, File.split(f)[1]
p File.expand_path(f) == path, File.absolute_path(f) == path, File.join(d, "a.txt") == path
p File.exist?(f), File.file?(f), File.directory?(f), File.directory?(d), File.size(f), File.zero?(f)
p File.stat(f).size, File.lstat(f).size, File.ftype(f), File.ftype(d), File.symlink?(f)
p File.identical?(f, path), File.realpath(f) == File.realpath(path), File.fnmatch?("*.txt", f)
p Dir.children(d), Dir.empty?(d), Dir.exist?(d), Dir.exist?(f), Dir.entries(d).sort
File.open(f) { |g| p g.gets }
p File.write(File.open("#{dir}/b.txt", "w"), "b"), File.read("#{dir}/b.txt")

p File.chmod(0600, f), File.utime(0, 0, f), File.mtime(path).to_i
p File.link(f, "#{dir}/c.txt"), File.truncate(f, 3), File.read(path)
p File.rename(f, "#{dir}/d.txt"), File.exist?(path)

def tried
  p yield
rescue TypeError, SystemCallError, IOError => e
  puts e.class
end
none = ARGV.empty? ? nil : f
tried { File.exist?(none) }
r, w = IO.pipe
tried { File.basename(r) }
[r, w].each(&:close)
tried { File.unlink(f) }   # (renamed: nothing has that name)
f.close
tried { File.basename(f) } # (a closed File still knows its path)

Dir.children(d).sort.each { |n| File.unlink(File.open("#{dir}/#{n}")) }
p Dir.children(d)
d.close
Dir.rmdir(dir)
