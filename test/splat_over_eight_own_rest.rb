# More than eight arguments spread into a method of the program's with a rest
# parameter, its name one a builtin has too.
class Own
  def include?(*a) = [:include?, a]
  def count(a, *b) = [:count, a, b]
  def delete(*a, &b) = [:delete, a, b ? b.call : :none]
  def fetch(*a, k: 0) = [:fetch, a, k]
  def index(*a, z) = [:index, a, z]
end
def inc(x, a) = x.include?(*a)
def own(x, *a) = x.include?(*a)
def cnt(x, a) = x.count(*a)
def lead(x, a) = x.include?(0, *a)
def trail(x, a) = x.include?(*a, :z)
def fixed(x, a) = x.include?(1, 2, 3, 4, 5, 6, 7, 8, *a)
def del(x, a, &b) = x.delete(*a, &b)
def fet(x, a) = x.fetch(*a, k: 1)
def idx(x, a) = x.index(*a)

o = Own.new
nine = (1..9).to_a
eight = (1..8).to_a
p inc(o, nine), inc(o, eight), own(o, *nine), inc(o, (1..20).to_a)
p cnt(o, nine), lead(o, nine), lead(o, eight), trail(o, nine), trail(o, eight), idx(o, nine)
p del(o, nine), del(o, nine) { :given }, fet(o, nine)
p inc([1, 2], [2]), own([1, 2], 3), cnt([1, 1], [1]), del([1, 2], [2]), del([1], [2]) { :no }, idx([5, 6], [6])

p fixed(o, [9]), fixed(o, [])

# one receiver and one list, each read once
$log = []
def recv(x) = ($log << :recv; x)
def once(x, a) = recv(x).include?(*a)
p once(o, nine), $log

# a receiver that is known to be a builtin
def ary = [1, 2]
def str = "abc"
def typed(a, b) = [ary.include?(*a), ary.delete(*a), ary.count(*a), ary.index(*a), str.delete(*b)]
p typed([1], ["a"])
