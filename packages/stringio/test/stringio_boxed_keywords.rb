# gets, readline and readlines with chomp: on a boxed StringIO, beside a
# class of the program's whose method takes the keyword itself.
require "stringio"

class Source
  def gets(sep = "|", chomp: false) = [sep, chomp]
end

class Named < StringIO
end

def boxed(v) = [v, 1, nil].first
def text = StringIO.new(+"ab\ncd\n\nef")

p boxed(text).gets(chomp: true)
p boxed(text).gets("c", chomp: true)
p boxed(text).gets("d", 3, chomp: true)
p boxed(text).gets(2, chomp: true)
p boxed(text).gets(chomp: false)
p boxed(text).readline(chomp: true)
p boxed(text).readlines(chomp: true)
p boxed(text).readlines("b", chomp: true)
p boxed(text).readlines(nil, chomp: true)
p boxed(Named.new(+"x\ny\n")).gets(chomp: true)

flag = [true, 1].first
p boxed(text).gets(chomp: flag)
[text, Source.new].each { |s| p s.gets("b", chomp: true) }
io = boxed(text)
lines = []
while (l = io.gets(chomp: true))
  lines << l
end
p lines, io.lineno
begin
  boxed(text).gets(foo: 1)
rescue ArgumentError => e
  puts e.message
end
