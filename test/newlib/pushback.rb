File.write("pushback.txt", "abc")
File.open("pushback.txt") do |f|
  p f.getc
  f.ungetc("X")
  p f.read_nonblock(1)
  p f.read_nonblock(1)
  p f.read_nonblock(1)
end
