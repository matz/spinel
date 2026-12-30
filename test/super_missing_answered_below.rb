# A super with nothing above it calls method_missing, which a class below the method's own may define.
class K
  def i(a)
    r = [1].map { |x| super(a + x) }
    r
  end
  def side(a) = super(tick(a))
  def tick(a) = (puts "tick"; a)
end
class S < K
  def method_missing(n, *a) = [:s, n, a]
end
class U < S
  undef_method :method_missing
end
class V < K
  def method_missing(n, *a) = n == :side ? [:v, a] : super
end
def t
  yield
rescue NoMethodError => e
  e.message[0, 40]
end
p t { S.new.i(1) }, t { S.new.side(1) }, t { V.new.side(2) }, t { V.new.i(2) }, t { K.new.side(3) }
