# A send whose name is a parameter each call of the method hands a Symbol: the
# names it can hold are those, and any other way to reach the method keeps the rest.
class Src
  def initialize(s) = @s = s
  def get(n) = "get #{n} #{@s}"
  def read(n = 0, m = 0) = "read #{n + m} #{@s}"
  def shut = "shut #{@s}"
  def close = "close #{@s}"
  def swap(n) = "swap #{n}"
end
class Odd
  def get(n) = n * 2
  def method_missing(name, *a) = [:mm, name, a]
  def respond_to_missing?(*) = true
end

class Plain
  def take(io, how, *rest) = io.__send__(how, *rest)
  def one(io) = take(io, :get, 4)
  def two(io) = take(io, :read, 2, 3)
  def three(io) = take(io, :nope, 1)
end
s = Src.new("a")
x = Plain.new
p x.one(s), x.two(s), x.one(Odd.new), x.two(Odd.new), x.three(Odd.new)
begin
  x.three(s)
rescue NoMethodError => e
  puts e.message
end
begin
  x.take(s)
rescue ArgumentError => e
  puts e.message
end

# a Method of it, a send of its name, a name built as the program runs
class ByMethod
  def pull(io, how) = io.send(how)
  def one(io) = pull(io, :shut)
end
p ByMethod.new.one(s), ByMethod.new.method(:pull).call(s, :close)
class BySend
  def pick(io, how) = io.send(how)
  def one(io) = pick(io, :shut)
end
p BySend.new.one(s), BySend.new.send(:pick, s, :close)
class ByBuilt
  def lift(io, how) = io.send(how)
  def one(io) = lift(io, :shut)
end
p ByBuilt.new.one(s), ByBuilt.new.send("li#{"ft"}", s, :close)
p ByBuilt.new.public_send(["li", "ft"].join, s, :close)

# an alias, a super, a delegator, a call with a splat, a parameter handed on
class ByAlias
  def haul(io, how) = io.send(how)
  alias tow haul
  alias_method :drag, :haul
  def one(io) = haul(io, :shut)
end
p ByAlias.new.one(s), ByAlias.new.tow(s, :close), ByAlias.new.drag(s, :close)
class Up
  def draw(io, how) = io.send(how)
end
class Down < Up
  def draw(io, how) = super(io, how == :shut ? :close : :shut)
end
p Up.new.draw(s, :shut), Down.new.draw(s, :shut), Down.new.draw(s, :close)
class BySplat
  def reach(io, how) = io.send(how)
  def one(io) = reach(io, :shut)
end
p BySplat.new.one(s), BySplat.new.reach(*[s, :close])
class ByParam
  def fetch_it(io, how) = io.send(how)
  def one(io) = fetch_it(io, :shut)
  def any(io, n) = fetch_it(io, n)
end
p ByParam.new.one(s), ByParam.new.any(s, :close)

# the parameter assigned, and a String the method changes
class Writes
  def set(io, how)
    how = :close if how == :shut
    io.send(how)
  end
  def add(io, how)
    how << "se"
    io.send(how)
  end
end
p Writes.new.set(s, :shut), Writes.new.add(s, +"clo")

# a list of the class's own methods, a Symbol made a block, an outside caller
class ByList
  def grab(io, how) = io.send(how)
  def one(io) = grab(io, :shut)
end
ByList.instance_methods(false).sort.each { |m| p ByList.new.send(m, s, *(m == :grab ? [:close] : [])) }
class ByCurry
  def tug(io, how) = io.send(how)
  def one(io) = tug(io, :shut)
  def each_of(io, names) = names.map { |n| tug(io, n) }
end
p ByCurry.new.one(s), ByCurry.new.each_of(s, [:close, :shut])

# on the class's side, and with a block
class Side
  def self.ask(o, how, &b) = o.public_send(how, &b)
  def self.all(o) = ask(o, :map) { |x| x + 1 }
end
p Side.all([1, 2]), Side.all(1..3)
