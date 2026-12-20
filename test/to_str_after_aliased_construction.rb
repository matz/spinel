def convert(object)
  p String.try_convert([object, 0].first)
end

class Token
  class << self
    alias make new
  end

  convert(Token.make)

  def to_str
    "ready"
  end
end

convert(Token.make)
