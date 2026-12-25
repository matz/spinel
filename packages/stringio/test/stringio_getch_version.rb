# StringIO#getch (added by io/console) and StringIO::VERSION
require "stringio"
require "io/console"

puts StringIO::VERSION
puts StringIO::VERSION >= "3.1.2"
puts StringIO::VERSION.frozen?

io = StringIO.new("fö\u00e9b")
p io.getch
p io.pos
p io.getch
p io.pos
p io.getch
p io.pos
p io.getch
p io.getch
p io.pos

io = StringIO.new("a")
begin
  io.getch(1)
rescue ArgumentError => e
  puts e.message
end

io = StringIO.new("abc")
io.close_read
begin
  io.getch
rescue IOError => e
  puts e.message
end

io = StringIO.new("xy")
p io.getc
p io.getch
p io.getch
