# `send(:new, ...)` of a Data class hands its positionals to initialize as keywords, as `new` does
def t
  p yield
rescue ArgumentError => e
  p e.message
end
C = Data.define(:q) do; def initialize(q:) = super; end
t { C.new(4) }
t { C[4] }
t { C.send(:new, 4) }
k = [C, 1][ARGV.size]
t { k.new(4) }
t { k.new(q: 4) }
t { k[4] }
D = Data.define(:q, :r) do; def initialize(q:, r: 9) = super(q: q, r: r); end
j = [D, 1][ARGV.size]
t { j.new(1) }
t { j.new(1, 2) }
t { D.send(:new, 1) }
t { j.new(1, 2, 3) }
t { k.new }
E = Data.define(:q)
e = [E, 1][ARGV.size]
t { e.new(4) }
t { E.send(:new, 4) }

# a class which gets a `new` of its own later: the calls ahead of it build the object, those behind reach it
Later = Data.define(:q) do
  def initialize(q:) = super
end
def sent(x) = Later.send(:new, x)
def public_sent(x) = Later.public_send(:new, x)
p sent(1), public_sent(1)
class Later
  def self.new(x) = [:late, x]
end
p sent(2), public_sent(2)

Keywords = Data.define(:q) do
  def initialize(q:) = super
end
def splatted(x) = Keywords.send(:new, x)
p splatted(1)
class << Keywords
  def new(*a, **k) = [:late, a, k]
end
p splatted(2)

# an alias in an ordinary class body makes an instance method
Aliased = Data.define(:q) do
  def initialize(q:) = super
end
class Other
  def make = 1
  alias new make
  alias_method :new, :make
end
p Aliased.send(:new, 1), Aliased.public_send(:new, 1), Aliased.__send__(:new, 1)
