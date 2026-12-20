# In a program with its own `<<` method, `@chunks ||= []` is the Array write
# that makes `@chunks << chunk` an Array push: @chunks is an Array of
# Strings and shift_chunk returns a String or nil (the Makefile's infer-test
# compiles this with --warn-widen).
class Sink
  def initialize
    @n = 0
  end

  def <<(v)
    @n += v.size
    self
  end

  def n = @n
end

class Queue2
  def initialize
    @chunks = nil
  end

  def push_chunk(chunk)
    @chunks ||= []
    @chunks << chunk
    true
  end

  def shift_chunk
    @chunks&.shift
  end

  def discard
    @chunks = nil
  end
end

def collect(words)
  out ||= []
  words.each { |w| out << w.upcase }
  out
end

q = Queue2.new
p q.shift_chunk
p q.push_chunk("ab"), q.push_chunk("cd")
p q.shift_chunk, q.shift_chunk, q.shift_chunk
q.push_chunk("ef")
q.discard
p q.shift_chunk
q.push_chunk("gh")
p q.shift_chunk.upcase
p collect(%w[a b])

s = Sink.new
s << "abc" << "de"
p s.n
