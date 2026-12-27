# A blockless each_line chained into map, with_index or the like on a
# File (typed or boxed) walks the File's lines: IO has no lines, which a
# String's chain takes, and the String's keeps it.
path = "#{ENV.fetch("TMPDIR", "/tmp")}/spinel_io_each_line_chain_#{Process.pid}.txt"
File.binwrite(path, "abc\ndef\nghi\n")
f = File.open(path)
p f.each_line.map(&:size)
f.rewind
p f.each_line.with_index.map { |l, i| [i, l.size] }
f.rewind
r = f.each_line.with_index { |l, i| p [l, i] }
p r.class
f.close
g = [File.open(path), 1][0]
p g.each_line.map(&:size)
g.close
s = "x\ny\n"
p s.each_line.map(&:size)
t = [s, 1][0]
p t.each_line.map(&:size)
File.open(path) { |h| p h.each_line.with_index.map { |l, i| [i, l.size] } }
File.delete(path)
