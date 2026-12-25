# File.read, IO.read and File.binread with a length that start at or past
# the end of the file answer nil, as IO#read(n) does there; a length of 0
# and no length answer "".
d = "#{ENV.fetch("TMPDIR", "/tmp")}/spinel_file_read_eof_#{Process.pid}"
Dir.mkdir(d)
Dir.chdir(d)
File.binwrite("f", "abc")
p File.read("f", 2, 100)
p File.read("f", 2, 3)
p File.read("f", nil, 100)
p File.read("f", 0, 100)
p IO.read("f", 2, 100)
p File.binread("f", 2, 100)
File.binwrite("e", "")
p File.read("e", 2)
p File.read("e", 0)
p File.binread("e", 1)
x = File.read("e", 1)
p x.nil?
p [File.read("f", 1, 5), 1][0]
begin; File.read("f", 1, 5).size; rescue NoMethodError => e; p e.class; end
File.delete("f", "e")
Dir.chdir("/")
Dir.rmdir(d)
