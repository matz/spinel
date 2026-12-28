# x.m(*list) on an Array, a Hash or a String, the list no plain local, beside a
# class of the program whose own m takes a rest parameter.
class Own
  def delete(*a, &b) = [:delete, a, b ? b.call : :none]
  def fetch(*a) = [:fetch, a]
  def include?(*a) = [:include?, a]
  def count(*a) = [:count, a]
  def index(*a) = [:index, a]
  def [](*a) = [:aref, a]
  def key?(*a) = [:key?, a]
  def gsub(*a) = [:gsub, a]
  def join(*a) = [:join, a]
  def start_with?(*a) = [:start_with?, a]
  def end_with?(*a) = [:end_with?, a]
end
def try(l)
  r = begin; yield; rescue StandardError => e; e.class; end
  puts "#{l} #{r.inspect}"
end
H = { a: [1], b: [] }
def args = [1]
def none = []
def two = [1, 2]
def ten = (1..10).to_a
def strs = ["a", "b"]
@iv = [1]
arr = [1, 2, 1]
hsh = { 1 => 2 }
try("arr") { [arr.dup.delete(*args), arr.fetch(*args), arr.fetch(*[7, :d].dup), arr.include?(*args), arr.count(*args), arr.index(*args), arr[*args], arr[*two]] }
try("arr none") { [arr.count(*none), arr.join(*none), arr.join(*["-"].dup)] }
try("ivar") { [arr.dup.delete(*@iv), arr.fetch(*@iv), arr.include?(*@iv), arr.count(*@iv), arr[*@iv]] }
try("const") { [arr.fetch(*H[:a]), arr.count(*H[:b])] }
try("hash") { [hsh.dup.delete(*args), hsh.fetch(*args), hsh.key?(*args), hsh[*args], hsh.include?(*args)] }
try("str") { ["aab".gsub(*strs), "aab".delete(*["a"].dup), "aab".include?(*["b"].dup), "aab".count(*["a"].dup), "aab"[*args], "aab"[*two]] }
o = Own.new
try("own") { [o.delete(*args), o.delete(*none), o.fetch(*two), o.include?(*ten), o.count(*none), o[*two], o.gsub(*strs), o.key?(*@iv), o.join(*none), o.index(*two)] }
try("own lead") { [o.delete(0, *args), o.fetch(0, *two), o.include?(0, *ten)] }
def nine = (1..9).to_a
def poly(x) = x.include?(*nine)
p poly(Own.new), poly(o)
try("too many") { [1].include?(*two) }
try("too few") { [1].fetch(*none) }
def blk(x, &b) = [1, 2].delete(*x.first(1), &b)
p blk([1]), blk([5]) { :none }

# a class of the program's that a builtin receiver does reach
class Array
  def member?(*a) = [:mine, a]
end
class Sub < Array
  def index(*a) = [:sub, a]
end
one = [1]
p one.member?(*args), one.member?(*ten), Sub.new([1]).index(*args), Sub.new([1, 2]).index(*nine)

# the receiver, the arguments and the list run once, in order
$log = []
def recv = ($log << :recv; [1, 2, 3])
def lead = ($log << :lead; 1)
def list = ($log << :list; [2])
p recv.fetch(*list), recv[lead, *list], $log

# the list is the one read when the call is made
class Held
  def initialize = @l = [0]
  def go = [[7, 8].fetch(*@l), [7, 8].fetch(*(@l << 9)), @l]
end
p Held.new.go

# a String takes any number of prefixes
def many = ["z"] * 9 + ["a"]
s = "aba"
try("affix") { [s.start_with?(*many), s.end_with?(*many), s.start_with?(*strs), s.start_with?(*none), o.start_with?(*many), o.end_with?(*strs)] }
