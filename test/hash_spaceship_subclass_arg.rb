# Hash#<=> compares the subclass argument by its Hash contents.
class H < Hash
  def ==(other) = false
end
h = H.new
h[:x] = 1
p({x: 1} <=> h)
p({x: 2} <=> h)
