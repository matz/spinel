# A blockless each_line given a separator, a limit or chomp: on a File is
# the Enumerator of the lines they make, read as it is walked; on a boxed
# File too, an Integer being the limit.
path = "#{ENV.fetch("TMPDIR", "/tmp")}/spinel_io_each_line_enum_#{Process.pid}.txt"
File.binwrite(path, "abc\ndef\nghi\n")
f = File.open(path)
p f.each_line(2).to_a
f.rewind
p f.each_line("e").to_a
f.rewind
p f.each_line(chomp: true).to_a
f.rewind
p f.each_line("e", 2).to_a
f.rewind
p f.each_line(nil).to_a
f.rewind
e = f.each_line("e", chomp: true)
p e.map(&:size)
f.rewind
p f.each(3).first(2)
f.close
g = [File.open(path), 1][0]
p g.each_line(2).to_a
g.rewind
p g.each_line("e").to_a
g.rewind
p g.each_line(chomp: true).to_a
g.close
File.delete(path)
