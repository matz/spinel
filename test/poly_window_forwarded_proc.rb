# each_slice and each_cons on a receiver known only at run time, given a
# proc the compiler cannot see the block of.
def slices(a, pr) = a.each_slice(2, &pr)
def windows(a, pr) = a.each_cons(2, &pr)

show = proc { |s| p s }
others = proc { |s| p [:o, s] }
recvs = [[1, 2, 3], { a: 1, b: 2 }, 1..4, "str"]
x = recvs.first
y = recvs[1]
z = recvs[2]
p slices(x, show).equal?(x)
p windows(x, others).equal?(x)
p slices(y, show).equal?(y)
p windows(z, show).equal?(z)
p slices(x, nil).class

# the Enumerator without a proc keeps the receiver, and each answers it
def slices1(a, pr) = a.each_slice(1, &pr)
def windows2(a, pr) = a.each_cons(2, &pr)
e = slices1(y, nil)
p e
p e.each { |s| s }
p windows2(y, nil)
p e.size

# a window is made as the proc takes it: an endless Range stops at a break
def run_slices(a, &b) = slices1(a, b)
def run_windows(a, &b) = windows2(a, b)
endless = [[1, 2], 1..][ARGV.size + 1]
p run_slices(endless) { |s| break s if s[0] > 1 }
p run_windows(endless) { |s| break s if s[0] > 2 }
p slices1(endless, nil).first(2)
p windows2(endless, nil).first(2)

# a Class's own each_slice and each_cons take the call
class Win
  def self.each_slice(n, &b) = [:slice, n, b.call(1)]
  def self.each_cons(n, &b) = [:cons, n, b.call(1)]
end
who = [[1, 2, 3], Win][ARGV.size + 1]
p slices1(who, proc { |v| v })
p windows2(who, proc { |v| v })

# many wide windows are walked one at a time
big = [(1..3000).to_a, 1][ARGV.size]
total = 0
windows = proc { |w| total += w.first }
def wide_windows(a, pr) = a.each_cons(1500, &pr)
wide_windows(big, windows)
p total

# a bounded Range without a proc is labeled by the Range
def labeled(a, n, pr) = a.each_slice(n, &pr)
span = [[1, 2, 3, 4, 5], {a: 1}, 1..5][ARGV.size + 2]
p labeled(span, 2, nil).inspect
p labeled(x, 2, nil).inspect

# a materialized Enumerator is walked as the windows are taken, and answers itself
def cons_of(a, n, pr) = a.each_cons(n, &pr)
enum_recv = [(1..50_000).each, 1][ARGV.size]
seen = 0
counter = proc { |w| seen += 1; throw :enough if seen == 2 }
catch(:enough) { cons_of(enum_recv, 25_000, counter) }
p seen
p cons_of(enum_recv, 25_000, nil).size
p cons_of([1, 2, 3].each, 2, proc { |w| w }).class

# an endless String Range streams
str_recv = [("a"..), 1][ARGV.size]
got = []
take_two = proc { |w| got << w; throw :done if got.size == 2 }
catch(:done) { slices(str_recv, take_two) }
catch(:done) { got.clear; windows(str_recv, take_two) }
p got
p slices(str_recv, nil).first(2)
p windows(str_recv, nil).size

# a finite program Enumerable answers itself after its windows
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
end
bag = [Bag.new(1, 2, 3), 1][ARGV.size]
p slices(bag, nil).each { |w| w }.equal?(bag)
p windows(bag, nil).each { |w| w }.equal?(bag)
long = [(1..3000), 1][ARGV.size]
p wide_windows(long, nil).each { |w| w }.equal?(long)
