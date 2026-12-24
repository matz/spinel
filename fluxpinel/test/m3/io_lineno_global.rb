# $. is the line number of the last line read from an IO
require "stringio"
require "English"
require "tmpdir"
F = File.join(Dir.tmpdir, "fx_lineno_#{Process.pid}")
File.write(F, "a\nb\nc\n")
p $.
def chk(n) = puts("#{n} #{$..inspect}")
$. = 0; File.open(F) { |io| io.gets; io.gets; chk "gets" }
$. = 0; File.open(F) { |io| io.readline; chk "readline" }
$. = 0; File.open(F) { |io| io.each_line { chk "each_line" } }
$. = 0; File.open(F) { |io| io.each { chk "each" } }
$. = 0; File.open(F) { |io| io.readlines; chk "readlines" }
$. = 0; IO.foreach(F) { chk "IO.foreach" }
$. = 9; IO.readlines(F); chk "IO.readlines"
$. = 9; File.read(F); chk "File.read"
$. = 0; File.open(F) { |io| io.gets; io.lineno = 7; chk "lineno="; io.gets; chk "after" }
$. = 0; File.open(F) { |io| io.gets(nil); chk "gets nil"; io.gets; chk "eof" }
$. = 0; File.open(F) { |io| io.read(1); io.getc; chk "getc" }
$. = 0; s = StringIO.new("x\ny\nz\nw\n"); s.gets; chk "sio gets"; s.readline; chk "sio readline"
$. = 0; s.each_line { chk "sio each_line" }
$. = 0; s.rewind; s.readlines; chk "sio readlines"
$. = 0; File.foreach(F, chomp: true) { chk "foreach chomp" }
$. = 0; File.open(F).each_line.with_index { chk "enum" }
$. = 4
p $., $NR, $INPUT_LINE_NUMBER
begin; $. = nil; rescue TypeError; puts "TypeError"; end
ARGF_LINES = File.open(F) { |io| io.readline; $. }
p ARGF_LINES
File.delete(F)
