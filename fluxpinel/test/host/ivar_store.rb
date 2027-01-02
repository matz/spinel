# A script stores in the ivars of objects of the kernel (FxStore,
# test/kernel/app.rb), each a field of one type there: a value of the type
# is stored, and the kernel reads it. test/host/ivar_store_kinds.rb has the
# values of another type.

p FxStore.warm
s = FxStore.new
# a method of the script
class FxStore
  attr_writer :sym, :counts

  def fill(time, re, cls)
    @span = 1...4
    @time = time
    @re, @cls = re, cls
    @names = { 7 => "g" }
    @letters = "x".."z"
    @ratio *= 2
    @text = "new"
    @list = [4, 5]
    @count += 10
    self
  end

  def own=(x)
    @own = x
  end

  attr_reader :own
end
p s.fill(Time.at(400 * 86400).utc, /b/, Integer).state, s.total, s.bump
s.sym = :z
s.counts = { "x" => 5, "y" => 6 }
p s.state, s.total
s.own = [1]
p s.own, s.instance_variables.include?(:@own)

# instance_variable_set
p s.instance_variable_set(:@sym, :set), s.instance_variable_set("@counts", {}), s.state
p s.instance_variable_set(:@maybe, 0.5), s.state[11], s.instance_variable_set(:@maybe, nil), s.state[11]
s.instance_variable_set(:@owner, FxKernel.make("other"))
p s.owner_name
s.instance_variable_set(:@text, :lit.to_s)
p s.state[9], s.instance_variable_get(:@text)
begin
  s.instance_variable_set("text", "x")
rescue NameError => e
  p e.message
end

# an object of a class with an inspect of its own, and of one below it
n = FxStore::Named.new
n.instance_variable_set(:@n, 4)
u = FxStore::Under.new
u.instance_variable_set(:@f, 2.5)
u.instance_variable_set(:@m, :w)
p n, n.n, u.f, u.m, u.n

# a frozen object keeps its ivars, whatever the value and the name
f = FxStore.new.freeze
[[:@sym, :z], [:@sym, 1], [:@none, 1]].each do |name, v|
  f.instance_variable_set(name, v)
rescue FrozenError => e
  p e.class
end
p f.state

# the values live as long as the object
200.times { |i| s.instance_variable_set(:@counts, { "k#{i}" => i }); s.instance_variable_set(:@list, [i, i]) }
GC.start
p s.state[1], s.state[10]
