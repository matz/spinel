# `private :m` or `public :m` in a reopened subclass, m inherited: the subclass gets an entry of its own when
# the word runs, so the calls before it, and a later word of the superclass's, go by what stands then.
class Base
  attr_accessor :val
  def one(a, b = 2, *r, k: 3, **o, &bl) = [a, b, r, k, o, bl&.call]
  def two = yield 5
  def ask? = true
  protected def three = 3
  def peek(o) = o.three
end
module Mixed; def mod(x) = [:mod, x]; end
class Kid < Base; end
class Base; include Mixed; end

def t(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{label}: #{e.message}"
end

def all(o)
  t("val") { o.val = 4; o.val }
  t("one") { o.one(1) }
  t("one all") { o.one(1, 5, 6, k: 4, z: 1) { 9 } }
  t("two") { o.two { |x| x + 1 } }
  t("three") { o.three }
  t("mod") { o.mod(4) }
  t("send") { [o.send(:two) { 0 }, o.respond_to?(:two), o.respond_to?(:two, true)] }
  t("sym") { [o].map(&:ask?) }
end

all(Base.new)
all(Kid.new)
p Base.new.peek(Kid.new)
class Kid
  private :val, :one, :two, :ask?
  public :three
  private :mod
  def inner = [val, one(1), ask?]
end
all(Kid.new)
all(Base.new)
p Base.new.peek(Kid.new), Kid.new.inner
class Kid
  public :val, :one
  public "mod"
end
all(Kid.new)

# the superclass's word comes first
class Base
  private :one, :two
end
all(Kid.new)
all(Base.new)
class Kid
  public :two
end
all(Kid.new)

# defs of another shape, and a def after the word
class Base
  def two(*) = :base2
end
all(Kid.new)
class Kid
  def two(n = 1) = [:kid, n]
end
all(Kid.new)

# a later def over an inherited attribute
class Attr; attr_accessor :v; end
class Over < Attr; end
def both(o) = p([(o.v = 3), o.v])
both(Attr.new)
both(Over.new)
class Over
  def v = 7
  def v=(x)
    @v = x * 2
  end
end
both(Over.new)
both(Attr.new)

# with a method_missing
class Miss
  attr_reader :r
  def bar(a) = [:bar, a]
  def method_missing(n, *a) = [:mm, n, a]
  def respond_to_missing?(*) = true
end
class Miss2 < Miss; end
def mm(o) = p(o.bar(1), o.r)
mm(Miss.new)
mm(Miss2.new)
class Miss; private :bar, :r; end
mm(Miss.new)
mm(Miss2.new)
class Miss2; public :bar, :r; end
mm(Miss.new)
mm(Miss2.new)
