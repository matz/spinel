# IO#lineno= on a boxed File sets the count the next gets goes on from,
# and the assignment answers its operand, as on a typed File.
path = "#{ENV.fetch("TMPDIR", "/tmp")}/spinel_io_lineno_set_#{Process.pid}.txt"
File.binwrite(path, "abc\ndef\nghi\n")
h = [File.open(path), 1][0]
x = (h.lineno = 7)
p x
h.gets
p h.lineno
p(h.lineno = 2)
h.gets
p h.lineno
h.close
File.delete(path)
