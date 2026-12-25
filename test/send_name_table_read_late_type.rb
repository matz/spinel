# A send by an element of a table read by a Range, a Regexp or two arguments takes the names the program spells,
# wherever the table's type is found: `out_of_reach`, which no name spells, isn't compiled.
class R
  def one = 1
  def two = 2
  def out_of_reach = binding.local_variable_set(:q, 1)
  def set = (@t = { (1..3) => :one, (4..6) => :two }; self)
  def from_set = send(@t[1..3])
  def from_const = (t = TABLE; send(t[4..6]))
  def own = (@own = Own.new; self)
  def from_own = send(@own[2, 1])
end
class Held
  def initialize(t) = @t = t
  def go(o) = o.send(@t[4..6])
end
class Own
  def [](a, b) = a > b ? :one : :two
end
TABLE = { (1..3) => :one, (4..6) => :two }
p R.new.set.from_set, R.new.from_const, R.new.own.from_own
p Held.new({ (1..3) => :one, (4..6) => :two }).go(R.new)

def param(o, t) = o.send(t[1..3])
def local(o, t)
  k = t
  n = k[4..6]
  o.send(n)
end
def by_var(o, t, r) = o.send(t[r])
def hop(o, t) = param(o, t)
def default(o, t = nil) = (t ||= { (1..3) => :two }; o.send(t[1..3]))
def two_args(o, t) = o.send(t[2, 1])
def own_range(o, t) = o.send(t[/a/])
r = R.new
t = { (1..3) => :one, (4..6) => :two }
p param(r, t), local(r, t), by_var(r, t, 1..3), hop(r, t), default(r)
p two_args(r, Own.new), own_range(r, { /a/ => :one })
[t].each { |x| p r.send(x[1..3]) }
p [:one, :two, :one].then { |a| a[0, 2].map { |n| r.send(n) } }
