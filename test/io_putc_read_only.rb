# IO#putc on a File open for reading alone is IOError "not opened for
# writing", as IO#write's is, for a String and an Integer, on a typed File
# and a boxed one; an empty String writes nothing and raises nothing.
path = "#{ENV.fetch("TMPDIR", "/tmp")}/spinel_io_putc_ro_#{Process.pid}.txt"
File.binwrite(path, "abc")
f = File.open(path)
g = [f, 1][0]
[-> { f.putc("k") }, -> { f.putc(66) }, -> { g.putc("k") }, -> { g.putc(66) }, -> { f.putc("") }].each do |l|
  p l.call
rescue IOError => e
  p [e.class, e.message]
end
f.close
p File.binread(path)
File.delete(path)
