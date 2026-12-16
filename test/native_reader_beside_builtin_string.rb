require "stringio"

def read_text(source)
  [source.string, 1]
end

s = +"abc"
io = StringIO.new(s)
matched = /b/.match(s)
first = read_text(io)
second = read_text(matched)
s << "!"
p first[0].equal?(s), first[0], second[0]
