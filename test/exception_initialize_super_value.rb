class NameError
  def initialize(msg = nil, *rest, **kw) = super("N: #{msg}", *rest, **kw)
end
class NoMethodError
  def initialize(m = nil) = super("M: " + m.to_s).tap { }
end
p NoMethodError.new("x").message

class IndexError
  def initialize(msg)
    super(msg)
    "saved"
  end
end
class KeyError
  def initialize(msg)
    super(msg).tap { |value| p value }
  end
end
p KeyError.new("k").message
