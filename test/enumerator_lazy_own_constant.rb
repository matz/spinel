# a class's own constant Lazy is the one its body names
class Enumerator::Lazy
  Lazy = 17
  def self.marker = Lazy
end
l = [1].lazy
p l.class.marker
