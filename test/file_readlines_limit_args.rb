# File.readlines / IO.readlines / File.foreach given a nil separator, a
# limit or a separator and a limit: CRuby reads a lone nil or String as the
# separator and anything else as the limit. The class-method arm passed every
# argument as the separator, so each of these raised TypeError. A limit of 0
# is refused once the file is open, after a missing file's Errno::ENOENT.
require "tmpdir"

path = File.join(Dir.tmpdir, "spinel_file_readlines_limit_#{Process.pid}.txt")
File.write(path, "a\nbb\n\nccc\n")
p File.readlines(path, nil)
p File.readlines(path, 2)
p File.readlines(path, "b", 2)
p File.readlines(path, nil, 2)
p File.readlines(path, -1)
p File.readlines(path, 2, chomp: true)
p File.readlines(path, nil, chomp: true)
p File.readlines(path, "")
p IO.readlines(path, nil)
p IO.readlines(path, 2)
p File.foreach(path, 2).to_a
[nil, 3, "b"].each { |x| p File.readlines(path, x) }
begin
  File.readlines(path, 0)
rescue ArgumentError => e
  p [e.class, e.message]
end
begin
  File.readlines(path + ".missing", 0)
rescue SystemCallError => e
  p e.class
end
begin
  File.readlines(path, :x)
rescue TypeError => e
  p [e.class, e.message]
end
File.delete(path)
