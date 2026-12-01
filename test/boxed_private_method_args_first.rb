# A private method called on a boxed receiver raises NoMethodError after its
# arguments run, as CRuby evaluates them first: `||=` and `+=` on a private
# writer, the writer as a statement and as a value, and a private method
# with an argument.
class P
  attr_reader :f

  private

  def f=(x)
    @f = x
  end

  def pm(x) = x
end

class Q
  attr_reader :f

  def f=(x)
    @f = x
  end

  def pm(x) = x
end

def side(label)
  puts "side #{label}"
  1
end

def t(label)
  yield
rescue NoMethodError, NameError => e
  puts "#{label}: #{e.class} #{e.name}"
end

q = [P.new, Q.new][0]
t("or-assign") { q.f ||= side(:or) }
t("or-assign undefined") { q.f ||= nope }
t("statement") { q.f = side(:statement) }
t("value") { x = (q.f = side(:value)) }
t("method") { q.pm(side(:method)) }
t("op-assign") { q.f += side(:op) }
