class Sink
  def <<(v)
    v
  end
end

class MixedBox
  def initialize
    @mixed = []
  end

  def fill_int(n)
    a = @mixed
    a << n
  end

  def fill_str(s)
    a = @mixed
    a << s
  end

  def all
    @mixed
  end
end

m = MixedBox.new
m.fill_int(1)
m.fill_str("two")
p m.all
p(Sink.new << 9)
