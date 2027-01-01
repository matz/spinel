# A stage of a lazy chain runs the Proc or Method it is handed by `&`.
big = proc { |v| v > 3 }
dbl = proc { |v| v * 2 }
p (1..).lazy.select(&big).first, (1..9).lazy.reject(&big).to_a
p [1, 2, 3].lazy.map(&dbl).first(2), [1, 2, 3].lazy.map(&dbl).select(&big).to_a
p (1..).lazy.take_while(&dbl).first(1), (1..9).lazy.drop_while(&proc { |v| v < 7 }).to_a
p (1..).lazy.filter_map(&dbl).first(2), (1..).lazy.flat_map(&proc { |v| [v, -v] }).first(3)
p [1, 2, 3, 4].lazy.uniq(&:odd?.to_proc).to_a

ODD = ->(v) { v.odd? }
def neg(v) = -v
add = 5.method(:+)
p (1..).lazy.select(&ODD).first(2), (1..).lazy.map(&method(:neg)).first(2), (1..).lazy.map(&add).first(2)

# a method's own block, named or not, and a Proc it takes
def own(s, &blk) = s.lazy.map(&blk).to_a
def anon(s, &) = s.lazy.select(&).first(2)
def arg(s, b) = s.lazy.reject(&b).sum
p own([1, 2]) { |v| v + 1 }, anon(1..9) { |v| v > 3 }, arg([1, 2, 3], proc { |v| v == 2 })

# a chain held in a local keeps the Proc it was made with
pr = proc { |v| v * 2 }
l = (1..5).lazy.map(&pr)
pr = proc { |v| v * 100 }
p l.first(2), (1..5).lazy.map(&pr).first(2)

class Scale
  def initialize = @f = proc { |v| v + 1 }

  def twice
    l = [1, 2].lazy.map(&@f)
    @f = proc { |v| -v }
    [l.to_a, [1, 2].lazy.map(&@f).to_a]
  end
end
p Scale.new.twice

def make(n) = (puts "make"; proc { |v| v * n })
l = [1, 2].lazy.map(&make(3))
puts "made"
p l.first, l.to_a

# several values yielded at once, and a pair
e = Enumerator.new { |y| y.yield 1, 2; y << [3, 4]; y << 5 }
p e.lazy.map(&proc { |a, b| [a, b] }).to_a, e.lazy.map(&proc { |a| a }).to_a
pair = proc { |a, b| "#{a}-#{b}" }
p({ a: 1, b: 2 }.lazy.map(&pair).to_a, %w[x y].each_with_index.lazy.map(&pair).to_a)
