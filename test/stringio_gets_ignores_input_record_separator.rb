require "stringio"
$/ = ";"
sio = StringIO.new("q;r;s")
p sio.gets
p sio.each_line.to_a
