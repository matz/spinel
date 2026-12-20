require 'tmpdir'

path = File.join(Dir.tmpdir, "spinel-reopen-side-#{$$}")
save = STDIN.dup

rw = File.open(path, File::RDWR | File::CREAT | File::TRUNC)
STDIN.reopen(rw)
STDIN.print "a"
STDIN.write "b"
STDIN.reopen(save)
rw.close
p File.read(path)

w = File.open(path, "w+")
w.write "x"
STDIN.reopen(w)
STDIN.puts "y"
STDIN.reopen(save)
w.close
p File.read(path)

rd, wr = IO.pipe
f = File.open(path)
f.reopen(wr)
f.print "piped"
f.close
wr.close
p rd.read
rd.close

r = File.open(path)
_, w2 = IO.pipe
[[STDIN, w2], [STDOUT, r], [STDERR, r]].each do |std, other|
  begin
    std.reopen(other)
  rescue ArgumentError => e
    p e.message
  end
end
r.close
begin
  STDOUT.reopen(path, "r")
rescue ArgumentError => e
  p e.message
end
begin
  STDIN.reopen(path, "w")
rescue ArgumentError => e
  p e.message
end
p File.read(path)

File.unlink(path)
puts "done"
