class Money
  class << self
    attr_accessor :rate
  end
end
class Dear < Money; end
def get(k) = k.method(:rate)
def set(k) = k.method(:rate=)
p set(Money).call(3), get(Money).call
p set(Dear).call(8), get(Dear).call, get(Money).call

reader = get(Money)
writer = set(Dear)
p reader.receiver, writer.receiver, reader.arity, writer.arity
p writer.call(9), reader.call, get(Dear).call

class Blank; end
def attempt
  yield
rescue NameError, ArgumentError => e
  p e.class, e.message
end
attempt { get(Blank) }
attempt { set(Blank) }
attempt { reader.call(1) }
attempt { writer.call }
p reader.to_proc.call, writer.name
