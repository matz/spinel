# `l.method(:to_a)` where l is an object of the program or nil, and both have the
# method: nil gives a Method of its own, where the capture raised NameError.
class Base
  def initialize(n) = @n = n
  def to_a = [@n]
  def to_s = "base#{@n}"
  def to_h = { n: @n }
  def inspect = "#<Base #{@n}>"
  def &(o) = [:and, o]
  def nil? = :mine
  def own(x) = [:own, x]
end
class Kid < Base
  def to_s = "kid"
end
def of(l, n) = l.method(n)
def str(l) = l.method(:to_s)
def hsh(l) = l.method(:to_h)
def amp(l) = l.method(:&)
def isnil(l) = l.method(:nil?)
def insp(l) = l.method(:inspect)
def owned(l) = l.method(:own)
[Base.new(1), Kid.new(2)].each { |b| p str(b).call }
p str(nil).call, str(nil).owner, str(Base.new(3)).owner, str(Kid.new(3)).owner
p hsh(Base.new(4)).call, hsh(nil).call
p amp(Base.new(4)).call(1), amp(nil).call(1), amp(nil).arity
p isnil(Base.new(4)).call, isnil(nil).call
p insp(Base.new(4)).call, insp(nil).call
p owned(Base.new(4)).call(9)
begin
  owned(nil)
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end
class Holder
  def initialize(b) = @b = b
  def m = @b.method(:to_a)
end
p Holder.new(Base.new(5)).m.call, Holder.new(nil).m.call
x = ARGV.empty? ? nil : Base.new(6)
p x.method(:to_a).call, x.method(:to_a).unbind.class, x.method(:to_a).receiver
p [Base.new(7), Base.new(8)].map { |b| b.method(:to_a).call }

# nil answers through the program's own Object and NilClass methods
class Object
  def mark = [:object, self.class]
end
class NilClass
  def seen(x) = [:nil_seen, x]
end
class Plain
  def mark = :plain
  def seen(x, y = 1, *r, k: 2, &b) = [:plain_seen, x, y, r, k]
end
def mark_of(l) = l.method(:mark)
def seen_of(l) = l.method(:seen)
p mark_of(Plain.new).call, mark_of(nil).call, mark_of(nil).owner, mark_of(Plain.new).owner
p seen_of(nil).call(1)

# the object's Method keeps what it tells of its def
pl = Plain.new
m = seen_of(pl)
p m.arity, m.parameters, m.owner, m.name, m.receiver.equal?(pl), m.unbind.name
p m.call(1), m.call(1, 2, 3, k: 4), m.to_proc.call(5), [6].map(&m)
begin
  m.call
rescue ArgumentError => e
  puts e.message
end
p m == pl.method(:seen), m.hash == seen_of(pl).hash

# nil handed as a keyword, to a parameter after an optional one, or through another variable
def by_key(l:) = l.method(:to_a)
def after_opt(unused = 0, l) = l.method(:to_a)
def passed_on(l)
  m = l
  m = m
  m.method(:to_a)
end
p by_key(l: Base.new(1)).call, by_key(l: nil).call
p after_opt(Base.new(2)).call, after_opt(nil).call, after_opt(1, Base.new(3)).call
p passed_on(Base.new(4)).call, passed_on(nil).call

# nil before a splat, in a keyword spread, in parentheses, in a local a define_method block reads, at the top level and in a global
def before_splat(l, *rest) = l.method(:to_a)
def by_spread(l:) = l.method(:to_a)
p before_splat(Base.new(5)).call, before_splat(nil, *ARGV).call
p by_spread(l: Base.new(6)).call, by_spread(**{ l: nil }).call
def in_parens(k)
  y = Base.new(7)
  y = ((((((((((((((((((nil)))))))))))))))))) if k
  y.method(:to_a)
end
p in_parens(false).call, in_parens(true).call
class Maker
  x = Base.new(8)
  define_method(:made) { x.method(:to_a).call }
  p new.made
  x = nil
  p new.made
end
@x = Base.new(9)
p @x.method(:to_a).call
@x = nil
p @x.method(:to_a).call
$g = Base.new(10)
p $g.method(:to_a).call
$g = nil
p $g.method(:to_a).call

# an arm of an if with nothing in it, and a global written by its alias
def empty_arm(k)
  z = if k
  else
    Base.new(11)
  end
  z.method(:to_a)
end
p empty_arm(false).call, empty_arm(true).call
$h = Base.new(12)
alias $copy $h
p $h.method(:to_a).call
$copy = nil
p $h.method(:to_a).call
