# tap and then spread an Array across their block's parameters, an empty one too
p [].then { |x, y| [x, y] }
p [].yield_self { |x, y| [x, y] }
p([].tap { |x, y| p [x, y] })
e = []
p e.then { |x, y| [x, y] }
p [].then { |x, y = 2| [x, y] }
p [].then { |x,| x }
p [].then { |x, *y| [x, y] }
p [].then { |*x, y| [x, y] }
p [].then { [_1, _2] }
p [].then { |x| x }
p [1].then { |x, y| [x, y] }
def none = []
p none.then { |x, y| [x, y] }
# the program's own is_a? takes no part in the spread
class Array
  def is_a?(x) = false
end
p [].then { |x, y| [x, y] }
p none.then { |x, y| [x, y] }
