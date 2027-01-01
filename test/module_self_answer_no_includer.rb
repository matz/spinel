# A module's method that answers self (or a copy of it), called where the
# receiver's class does not include the module: the answer was typed as the
# module's own object, and the next call of the chain went to the module's
# method, which has no C, so the program did not build. The first call is a
# NoMethodError.
module Listed
  def where(_x) = dup
  def same = self
  def list = ["l"]
  def n = 1
end

class Base
  def copied = Base.new.where(1).list
  def itself_listed = Base.new.same.list
  def twice = Base.new.where(1).where(2).list
  def counted = Base.new.where(1).n + 1
  def held
    x = Base.new.same
    x.list
  end
end

class Kid < Base
  include Listed
end

def try
  p yield
rescue NoMethodError => e
  puts "#{e.name} on #{e.receiver.class}"
end

k = Kid.new
p k.where(1).list
p k.same.where(1).n
try { k.copied }
try { k.itself_listed }
try { k.twice }
try { k.counted }
try { k.held }

# the classes that do include it are dispatched to as before
module Chain
  def me = self
  def both(o) = [me.name, o.me.me.name, self.me.me.name]
end
class A
  include Chain
  def name = "a"
end
class B
  include Chain
  def name = "b"
end
p A.new.both(B.new)
p B.new.both(A.new)
p([A.new, B.new].map { |o| o.me.me.name })
