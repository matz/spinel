# A literal `&:sym` calls the program's own Symbol#to_proc, as CRuby does.
class Symbol
  def to_proc = lambda { |x, *r| "mine #{self} #{x.inspect} #{r}" }
end

def m(&b) = b.call("z")
def y = yield("w")
class Base
  def go(&b) = b.call(5)
end
class Sub < Base
  def go = super(&:succ)
end

p ["a"].map(&:upcase), m(&:upcase), y(&:upcase), m(&:upcase.to_proc)
p proc(&:upcase).call("a"), Proc.new(&:size).call("a"), lambda(&:upcase).call("a")
p :upcase.to_proc.call("a"), :upcase.to_proc.lambda?
p({ a: 1 }.map(&:first))
p %w[bb a].sort_by(&:size), [1, 2, 3].inject(&:+)
p Sub.new.go
p [1, 2].each_slice(1).map(&:first)
