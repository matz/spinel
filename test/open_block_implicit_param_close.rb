# File.open and Dir.open close their handle however the block ends, when the
# block names it `_1` or `it` too
require "tmpdir"

dir = Dir.mktmpdir("spinel_implicit_close")
path = File.join(dir, "f.txt")
File.write(path, "line\n")

d = nil
begin
  Dir.open(dir) { d = _1; raise "numbered" }
rescue => e
  p [e.message, (d.read rescue :closed)]
end
begin
  Dir.open(dir) { d = it; raise "it" }
rescue => e
  p [e.message, (d.read rescue :closed)]
end
r = Dir.open(dir) { d = it; break 7 }
p [r, (d.read rescue :closed)]
r = Dir.open(dir) { d = _1; next _1.class }
p [r, (d.read rescue :closed)]

f = nil
begin
  File.open(path) { f = _1; raise "numbered" }
rescue => e
  p [e.message, f.closed?]
end
begin
  File.open(path, "r") { f = it; raise "it" }
rescue => e
  p [e.message, f.closed?]
end
p File.open(path) { it.gets.chomp }, f.closed?
p File.open(path) { [_1.gets.chomp, _2] }

def first_size(path)
  g = nil
  File.open(path) { g = it; return g.gets.size }
ensure
  p g.closed?
end
p first_size(path)
p File.open(path) { |h| File.open(path) { [h.closed?, it.closed?] } }

File.delete(path)
Dir.rmdir(dir)
