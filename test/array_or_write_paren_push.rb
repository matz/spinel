# `(@chunks ||= []) << chunk` fills @chunks as `@chunks ||= []` followed by
# `@chunks << chunk` does: @chunks is an Array of Strings and shift_chunk
# returns a String or nil, beside a class with its own `<<` (the Makefile's
# infer-test compiles this with --warn-widen).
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

class Queue1
  def push_chunk(chunk)
    (@chunks ||= []) << chunk
    true
  end

  def shift_chunk
    @chunks&.shift
  end

  def size
    @chunks.size
  end

  def discard
    @chunks = nil
  end

  def empty?
    @chunks.nil? || @chunks.empty?
  end
end

q = Queue1.new
p q.shift_chunk, q.empty?
begin
  q.size
rescue NoMethodError => e
  puts e.message
end
p q.push_chunk("ab"), q.push_chunk("cd")
p q.size, q.empty?
p q.shift_chunk, q.shift_chunk, q.shift_chunk
q.push_chunk("ef")
q.discard
p q.empty?, q.shift_chunk
q.push_chunk("gh")
p q.shift_chunk.upcase

s = Sink.new
s << "abc" << "de"
p s.n
