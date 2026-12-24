# an Object.new runs Object's method of a builtin name, with a block
class Object
  def gsub(a, &b) = b.call(a)
  def each_slice(a) = yield(a)
  def scan(a, &b) = b.call(a)
end
p Object.new.gsub(2) { |x| x + 1 }
p Object.new.each_slice(3) { |x| x * 2 }
p Object.new.scan(4) { |x| x - 1 }
p "ab".gsub("a") { "z" }
p [1, 2].each_slice(2).to_a
