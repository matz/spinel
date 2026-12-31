class Item
  def ==(other)
    p :compared
    false
  end

  def eql?(other)
    p :checked
    false
  end

  def equal?(other)
    raise "unexpected equal?"
  end
end

[Struct.new(:key), Data.define(:key)].each do |type|
  item = Item.new
  a = type.new(item)
  b = type.new(item)
  c = type.new(Item.new)
  p a == b, a != b, a.eql?(b)
  p a == c, a != c, a.eql?(c)
  p type.new(1) == type.new(1.0), type.new(1).eql?(type.new(1.0))
end
