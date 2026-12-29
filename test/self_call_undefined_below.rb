# A method of a class calls, on self, a builtin's method that a class below undefines: no method there.
def try
  p yield
rescue NameError => e
  puts e.class, e.message, e.name.inspect
end

class Row < Array
  def sorted = sort
  def on_self = self.sort
  def firsts(n) = first(n)
  def count_up = size + 1
  def state = empty? ? :none : :some
  def each_twice
    each { |x| yield x * 2 }
  end
end
class Bare < Row
  undef_method :sort, :first
  undef size, empty?, each
end
class Below < Bare; end
class Again < Bare
  def sort = [:again]
end

r = Row.new([2, 1])
p r.sorted, r.on_self, r.firsts(1), r.count_up, r.state
r.each_twice { |x| p x }
b = Bare.new([2, 1])
try { b.sorted }
try { b.on_self }
try { b.firsts(puts("argument") || 1) }
try { b.count_up }
try { b.state }
try { b.each_twice { |x| p x } }
try { Below.new([1]).sorted }
try { Again.new([1]).sorted }
p r.sorted

class Table < Hash
  def names = keys
  def pick(k) = fetch(k)
end
class Shut < Table
  undef_method :keys, :fetch
end
t = Table.new
t[:a] = 1
p t.names, t.pick(:a)
s = Shut.new
s[:a] = 1
try { s.names }
try { s.pick(:a) }

class Word < String
  def loud = upcase
end
class Quiet < Word
  undef_method :upcase
end
p Word.new("a").loud
try { Quiet.new("a").loud }

class Walk
  include Enumerable
  def each = yield(1)
  def list = self.sort
  def text = inspect.size > 0
end
class Still < Walk
  undef_method :sort
  undef_method :inspect
end
p Walk.new.list, Walk.new.text
try { Still.new.list }
try { Still.new.text }

Pair = Struct.new(:a, :b) do
  def list = to_a
end
class Closed < Pair
  undef_method :to_a
end
p Pair.new(1, 2).list
try { Closed.new(1, 2).list }
