class NilClass
  def word = $word
  def half = 0.5
end
class Integer
  def word = "number"
  def half = self / 2
end
class Float
  def word = "float"
end
def value(flag)
  r = flag ? 8 : nil
  r.word
end
def fval(flag)
  f = flag ? 1.5 : nil
  f.word
end
def halves(flag)
  r = flag ? 9 : nil
  r.half
end
p value(false).equal?($word)
p value(true)
$word = :sym
p value(false), fval(false), fval(true)
p halves(true), halves(false)
p [1, nil, 3].map { |x| x.word }
