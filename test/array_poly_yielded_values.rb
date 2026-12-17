a = [1, nil, "s"]
p a.delete(nil) { :absent }
p a.delete(nil) { :absent }
p a
p [1, "s"].find { |v| v = "changed"; true }
b = [1, "s"]
p b.detect { b[0] = 42; true }
p b

a = [1, 2]
p a.each_index { |i| p i; a << 3 if i == 0 }
a = "after"
p a

class Clear
  def initialize(a) = (@a = a)
  def ==(other)
    @a.clear
    false
  end
end
a = [1, "other"]
a[0] = Clear.new(a)
p a.delete(:key) { :miss }
p a
