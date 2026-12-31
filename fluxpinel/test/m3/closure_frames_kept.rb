# The variables of a method or a block live as long as a Proc that was made in
# it, also the anonymous parameters that a Proc in a default comes before.
def shown(*list, **opts) = [list, opts.to_a]

def late_rest(first = proc { :default }, *, **)
  [first.call, proc { shown(*, **) }]
end
value, pass = late_rest
p value, pass.call
value, pass = late_rest(proc { :given }, 1, 2, k: 3)
GC.start
p value, pass.call

def forwards(...) = proc { shown(...) }
p forwards(1, two: 2).call
p forwards.call

def key_default(b = 7, a: proc { b.class }, **)
  [a, -> { shown(**) }]
end
a, rest = key_default(z: 26)
p a.call, rest.call
p key_default(a: 1)[1].call

# many variables, some changed after the Proc was made
def counter(start)
  a = b = c = d = e = nil
  step = 1
  bump = -> { start += step; [a, b, c, d, e].compact << start }
  a = :a
  e = [:e]
  [bump, ->(n) { step = n }]
end
bump, by = counter(10)
p bump.call
by.(5)
10.times { Array.new(100) { "x" * 10 } }
GC.start
p bump.call, bump.call

# blocks in blocks, each with its own
adders = (1..3).map { |n| base = n * 10; ->(x) { base += x; [n, base] } }
adders.each { |f| f.call(1) }
GC.start
p adders.map { |f| f.call(1) }

# numbered parameters, and a block that hands its frame on
p [[1, 2], [3, 4]].map { v = _1 + _2; -> { v + 1 } }.map(&:call), proc { [_1, _2] }.call([5, 6])
def twice = yield(1) + yield(2)
made = []
p twice { |v| made << -> { v * 100 }; v }
p made.map(&:call)

# visibility set in a class body where a Proc keeps the frame
class Kept
  MAKE = proc { self }
  private
  def hidden = 1
  public
  def seen = hidden
end
p Kept::MAKE.call, Kept.new.seen, Kept.new.respond_to?(:hidden)

# flip-flops belong to the frame
def flips(list) = list.select { |i| true if (i == 2)..(i == 4) }
p flips([1, 2, 3, 4, 5]), flips([4, 5, 2])

# local_variable_set of a binding after a collection
def bound(x) = binding
b = bound(3)
b.local_variable_set(:x, 4)
b.local_variable_set(:fresh, :new)
GC.start
p b.local_variable_get(:x), b.local_variable_get(:fresh), b.eval("x + 1")

p [nil, 1, "x"].map { a = -> { :kept }; [it, a.call] }
