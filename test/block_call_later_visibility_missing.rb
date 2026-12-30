# ...with a method_missing, which takes the call the word closes, and with break, next and return in the block
class A
  def each
    yield 1
    yield 2
    :done
  end
  include Enumerable
  def method_missing(n, *a, &b) = [:mm, n, a, b ? b.call(7) : nil]
  def respond_to_missing?(*) = true
end
def f(o)
  r = []
  x = o.each { |v| r << v; next v }
  p x, r
  o.each { |v| p v; break }
  p(o.map { |v| v + 1 })
  y = o.each { |v| break v * 50 }
  p y
  o.each { |v| return v } if r.size > 9
  r
end
p f(A.new)
class A
  private :each
end
p f(A.new)
class A
  public :each
end
p f(A.new)
