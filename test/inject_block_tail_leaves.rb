# inject over values of unknown type, where the block's last statement leaves it
class Coll
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
def ret(e) = e.inject(5) { |x, y| return [:ret, y] }
def ret_paren(e) = e.inject(5) { |x, y| (return [:ret, y]) }
[[6, 7], Coll.new, { a: 1 }].each do |e|
  p e.inject(5) { |x, y| break y }
  p e.inject(5) { |x, y| next y }
  p ret(e)
  p e.inject { |x, y| break y }
  p e.inject(5) { |x, y| y == 7 ? (break :seven) : x }
  p e.reduce(0) { |x, y| break }
  p e.inject(5) { |x, y| (break y) }
  p e.inject(5) { |x, y| ((break)) }
  p e.inject(5) { |x, y| (x; break y) }
  p ret_paren(e)
end
