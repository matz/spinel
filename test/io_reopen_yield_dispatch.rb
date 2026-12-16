# spinel: gc-stress
class IO
  def stream_only = yield 7
  def answer
    yield 1
    7
  end
  def each
    yield 1
    41
  end
end

class File
  def probe(a = self, b = a) = yield b
  def answer
    yield 2
    8 if closed?
  end
  def each
    yield 2
    :file_done
  end
end

begin
  File.stat(__FILE__).stream_only { |n| p n }
rescue NoMethodError
  p :missing
end

f = File.open(__FILE__)
p STDOUT.stream_only { |n| n }
f.probe { |v| p v.closed? }
x = 1
f.probe(x, &(x = 2; ->(v) { p v }))
p x
p STDOUT.each { |n| break :stopped if n == 99 }
p f.each { |n| break :stopped if n == 99 }
p f.each { |n| break :stopped if n == 2 }
p STDOUT.answer { |n| p n }
p f.answer { |n| p n }
f.close
p f.answer { |n| p n }
