# tally converts its argument past a program's own Hash.try_convert
class Conv
  def to_hash = {1 => 1}
end
class Hash
  def self.try_convert(x) = nil
end
p [1].tally(Conv.new)
p (1..2).tally(Conv.new)
