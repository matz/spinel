# reverse_each with a block that may be nil, in a Range subclass's own def
class R1 < Range
  def reverse_each(&b)
    return super(&b) if self.end.is_a?(Integer)
    7
  end
end
p R1.new(1, 3).reverse_each.first(2)
p R1.new(nil, 3).reverse_each.first(2)
class R2 < Range
  def reverse_each(&b)
    return super unless b
    super(&b)
  end
end
p R2.new(1, 3).reverse_each.first(2)
p R2.new(nil, 3).reverse_each.first(2)
R2.new(nil, 3).reverse_each { |x| p x; break if x < 0 }
