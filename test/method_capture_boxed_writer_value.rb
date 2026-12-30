# spinel: share
# x.method(:note=).call(v) gives what the writer returns, as any call of a
# Method does: a def's own value, nil included, and the argument where
# attr_writer, attr_accessor or Struct made the writer. An assignment gives the
# argument always.
class Silent
  def note=(v)
    @note = v
    nil
  end
end
class Chatty
  def note=(v)
    @note = v
    "noted #{v}"
  end
end
class Plain
  attr_writer :note
end
Row = Struct.new(:note)

class SilentError < StandardError
  def note=(v)
    @note = v
    nil
  end
end
class ChattyError < StandardError
  def note=(v)
    @note = v
    [:noted, v]
  end
end
class PlainError < StandardError
  attr_accessor :note
end

def called(x, v) = x.method(:note=).call(v)
def mapped(x, v) = [v, v].map(&x.method(:note=))
def rebound(x, v) = x.method(:note=).unbind.bind(x).call(v)
def sent(x, v) = x.send(:note=, v)
def assigned(x, v) = (x.note = v)

[Silent, Chatty, Plain, Row, SilentError, ChattyError, PlainError].each do |k|
  x = k.new
  puts "#{k}: #{called(x, 1).inspect} #{mapped(x, 2).inspect} #{rebound(x, 3).inspect}"
  puts "  sent #{sent(x, 4).inspect}, assigned #{assigned(x, 5).inspect}"
end

# every def of the name returns an Integer or nil
class Count
  def size=(n)
    n + 1
  end
end
class Lost < StandardError
  def size=(n)
    @size = n
    nil
  end
end
def sized(x, n) = x.method(:size=).call(n)
[Count.new, Lost.new].each { |x| p sized(x, 1) }

# a Hash's, a File's and a SizedQueue's own writer, beside program writers of the name
class Preset
  attr_writer :default
end
class Reader
  def pos=(v)
    @pos = v
  end

  def lineno=(v)
    @lineno = v
  end
end
class Pool
  def max=(v)
    @max = v
  end

  def timeout=(v)
    @timeout = v
  end
end
class Limits
  attr_accessor :max, :timeout
end
def preset(x, v) = x.method(:default=).call(v)
def seek(x, v) = x.method(:pos=).call(v)
def number(x, v) = x.method(:lineno=).call(v)
def limit(x, v) = x.method(:max=).call(v)
def wait_for(x, v) = x.method(:timeout=).call(v)
h = { a: 1 }
p preset(Preset.new, 5), preset(h, 5), h[:zz]
f = File.open(__FILE__)
p seek(Reader.new, 6), seek(f, 6), f.pos
p number(Reader.new, 7), number(f, 7), f.lineno
q = SizedQueue.new(1)
p limit(Pool.new, 8), limit(Limits.new, 8), limit(q, 8), q.max
wait_for(f, 2.5)
p wait_for(Pool.new, nil), f.timeout
f.close
