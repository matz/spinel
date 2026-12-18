# A `when` value, a pin, a boxed arm and a class value whose === yields:
# CRuby calls it with no block, so block_given? is false there, while a
# written call with a block still yields.

class Near
  def ===(x) = block_given? ? yield(x) : x.is_a?(Integer) && (x - 10).abs < 2
end

class Exact < Near
  def ===(x) = block_given? ? yield(x) : x == 10
end

class Small
  def self.===(x) = block_given? ? yield(x) : x.is_a?(Integer) && x < 5
end

class Big
  def self.===(x) = x.is_a?(Integer) && x > 100
end

def classify(v, m)
  case v
  when m then :near
  else :far
  end
end

n = Near.new
p(case 11 when n then :near else :far end)
p(case 13 when n then :near else :far end)
p(classify(9, n), classify(20, n))
p(n.===(3) { |x| x * 2 })

# a pin, with an Integer subject that can be nil
[11, nil, 30].each do |v|
  r = case v
      in ^n then :pinned
      else :other
      end
  p r
end

# a boxed arm: either class's own ===
[Near.new, Exact.new, "text"].each do |w|
  p(case 11 when w then :match else :no end)
end

# two arms in one statement
t = (case 10 when n then 1 else 0 end) + (case 50 when n then 10 else 20 end)
p t

# the class side, as a constant, a class value and a written call
p(case 3 when Small then :small else :other end)
[Small, Big, Integer].each do |k|
  p(case 3 when k then :yes else :no end)
  p(k === 200)
end
p([1, 7, 3].grep(Small))
p(Small.===(9) { |x| x > 8 })

# an optional parameter with a plain default, yielding or not: the arm passes
# the default
class Opt
  def ===(x, y = 1) = block_given? ? yield(x) : x == y
end

class OptPlain
  def ===(x, y = 2) = x == y
end

o = Opt.new
p(case 1 when o then :opt else :- end)
p(case 1; in ^o then :pin; else :-; end)
p(case [1] when o then :arr else :- end)
p(case 2 when OptPlain.new then :plain else :- end)

# a first parameter with a default takes the value; the default never runs
class First
  def ===(x = 0) = block_given? ? yield(x) : x == 1
end
f = First.new
p(case 1 when f then :first else :- end)
p(case 1; in ^f then :pin; else :-; end)
p([First.new, 5].map { |w| case 1 when w then :y else :n end })

# no === of its own: Kernel#=== asks the yielding ==
class Eq
  def ==(o) = block_given? ? yield(o) : o == 1
end
e = Eq.new
p(case 1 when e then :eq else :- end)
p(case 2 when e then :eq else :- end)
p(case e when Eq.new then :same else :- end)
