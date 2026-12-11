# A builtin class method that runs its block, handed a callable with &:
# the call runs it as it runs a literal block (each method's block-use row
# says it runs it), a nil callable takes the blockless form, and the
# method's own &b is handed on. A callable that may be nil (a parameter,
# send's too, an absent own block handed on, an instance variable a later
# write clears, a hash element, a ternary, a method's answer) is read once
# and tested; one only a maker sets (`||` of lambdas) is not, but a `proc`
# or `lambda` the program defines is no maker where it binds it. Dir[], which ignores a
# block, keeps ignoring it, and still converts an `&` operand: it runs one
# that acts, and one that is not a callable raises TypeError, after the
# arguments. The callable is taken once, as CRuby takes it, though it
# reassigns its variable; false is no block but a TypeError; `&x&.to_proc`
# may be nil. Dir.open closes the directory however the block ends.
require "tmpdir"
dir = File.join(Dir.tmpdir, "spinel_cmethod_runs_#{Process.pid}")
Dir.mkdir(dir)
path = File.join(dir, "f.txt")
File.write(path, "a\nb\n")
File.write(File.join(dir, "g.txt"), "x\n")
first = proc { |f| f.gets }
p File.open(path, &first)
size = ->(d) { d.children.size }
p Dir.open(dir, &size)
lines = []
keep = proc { |l| lines << l.chomp }
File.foreach(path, &keep)
IO.foreach(path, &keep)
p lines
names = []
Dir.each_child(dir) { |n| names << n }
p names.sort
def kids(d, &b) = Dir.each_child(d, &b)
got = []
kids(dir) { |n| got << n }
p got.sort
p kids(dir).class
none = nil
p File.foreach(path, &none).class
p Array.new(3, &->(i) { i * i })
here = Dir.pwd
Dir.chdir(dir, &->(d) { p File.basename(d) == File.basename(dir) })
p Dir.pwd == here

pat = File.join(dir, "*.txt")
base = ->(x) { File.basename(x) }
seen = []
log = proc { |x| seen << File.basename(x.to_s) }
def glob_with(pat, cb) = Dir.glob(pat, &cb)
p glob_with(pat, nil).map(&base).sort
p glob_with(pat, log)
def kids_with(d, cb) = Dir.each_child(d, &cb)
p kids_with(dir, nil).class
class Runner
  def initialize(cb) = @cb = cb
  def each_line(f) = IO.foreach(f, &@cb)
  def open(f) = File.open(f, &@cb)
end
p Runner.new(nil).each_line(path).class
p Runner.new(nil).open(path).class
p Runner.new(proc { |f| f.class }).open(path)
cbs = { none: nil, log: log }
p Dir.glob(pat, &cbs[:none]).map(&base).sort
p Dir.foreach(dir, &cbs[:log])
flag = ARGV.empty?
p File.foreach(path, &(flag ? nil : log)).class
p File.foreach(path, &(flag ? log : nil))
def no_cb = nil
def make_cb = proc { |i| i + 1 }
p Dir.glob(pat, &no_cb).map(&base).sort
p Array.new(2, &make_cb)
here = Dir.pwd
p Dir.chdir(dir, &cbs[:none])
Dir.chdir(here)
p seen.sort
p Dir[pat, &log].map(&base).sort
p Dir[pat] { |x| seen << :ran }.map(&base).sort
def aref_with(pat, cb) = Dir[pat, &cb]
p aref_with(pat, log).map(&base).sort
p seen.size
p send(:glob_with, pat, nil).map(&base).sort
def own_absent(pat, &blk) = glob_with(pat, blk)
p own_absent(pat).map(&base).sort
class Clearing
  attr_writer :b
  def initialize(pat) = (@pat = pat; @b = proc { |x| $cleared << :held })
  def clear = @b = nil
  def run = Dir.glob(@pat, &@b)
end
$cleared = []
c = Clearing.new(pat)
p c.run
c.clear
p c.run.size
c2 = Clearing.new(pat)
c2.b = nil
p c2.run.size
c3 = Clearing.new(pat)
c3.instance_variable_set(:@b, nil)
p c3.run.size
p $cleared
either = (flag && lambda { |x| $cleared << :first }) || lambda { |x| $cleared << :second }
p Dir.glob(pat, &either)
p $cleared.size
def logged_into(seen) = (seen << :made; proc { |x| seen << :ran })
marks = []
p Dir[pat, &logged_into(marks)].map(&base).sort, marks
five = 5
begin
  Dir[pat, &five]
rescue TypeError => e
  p e.message
end
def five_into(marks) = (marks << :five; 5)
begin
  Dir[pat, &five_into(marks)]
rescue TypeError => e
  p e.message, marks
end
class Converts
  def to_proc = proc { |x| $cleared << :converted }
end
p Dir[pat, &Converts.new].size
class OwnMakers
  def lambda = nil
  def proc = nil
  def run(pat) = (b = lambda { |x| }; c = proc { |x| }; [Dir.glob(pat, &b).size, Dir.glob(pat, &c).size])
end
p OwnMakers.new.run(pat)
swap = proc { |l| marks << [:first, l.chomp]; swap = proc { |m| marks << [:second, m.chomp] } }
File.foreach(path, &swap)
@swap = proc { |l| marks << [:ifirst, l.chomp]; @swap = proc { |m| marks << [:isecond, m.chomp] } }
File.foreach(path, &@swap)
p marks.last(4)
maybe_cb = ARGV.size > 5 ? :to_s.to_proc : nil
p [1].map(&maybe_cb&.to_proc).class, Dir.glob(pat, &maybe_cb&.to_proc).size
not_block = ARGV.size > 5 ? ->(x) {} : false
begin
  [1].map(&not_block)
rescue TypeError => e
  p e.message
end
begin
  Dir.glob(pat, &not_block)
rescue TypeError => e
  p e.message
end
seen_dir = nil
boom = proc { |d| seen_dir = d; raise "boom" }
begin
  Dir.open(dir, &boom)
rescue => e
  p e.message
end
begin
  seen_dir.read
rescue IOError => e
  p e.message
end
begin
  Dir.open(dir) { |d| seen_dir = d; raise "lit" }
rescue => e
  p e.message
end
begin
  seen_dir.read
rescue IOError => e
  p e.message
end
p Dir.open(dir) { |d| seen_dir = d; break d.fileno.class }
begin
  seen_dir.read
rescue IOError => e
  p e.message
end
later = nil
begin
  Dir[(later = 2; pat), &later]
rescue TypeError => e
  p e.message
end
set_later = -> { later = 3 }
later = nil
begin
  Dir[(set_later.(); pat), &later]
rescue TypeError => e
  p e.message
end
@later = nil
def later_pat(pat) = (@later = 4; pat)
begin
  Dir[later_pat(pat), &@later]
rescue TypeError => e
  p e.message
end
# the conversion runs after the receiver and the arguments
class OrderConv
  def to_proc = (puts "to_proc"; proc { |x| x })
end
begin
  Dir.glob((puts :arg; pat), &not_block)
rescue TypeError => e
  p e.message
end
begin
  (puts :recv; [1]).each_slice((puts :arg; 1), &not_block)
rescue TypeError => e
  p e.message
end
p Dir.glob((puts :arg; pat), &OrderConv.new), (puts :recv; [1]).map(&OrderConv.new)
maybe_pr = ARGV.size > 5 ? false : proc { |x| x }
p (puts :recv; [4]).each_with_index.map(&maybe_pr)
# a block's implicit parameter is closed at every exit too
opened = nil
begin
  Dir.open(dir) { opened = _1; raise "numbered" }
rescue => e
  p [e.message, (opened.read rescue :closed)]
end
begin
  File.open(path) { opened = it; raise "it" }
rescue => e
  p [e.message, opened.closed?]
end
# a top-level `lambda` or `proc` defined later: Kernel's before the def, the
# program's after it
early = lambda { |x| x.to_s + "!" }
early_pr = proc { |x| x.to_s + "?" }
p early.call(1), early.lambda?, early_pr.call(1), early_pr.lambda?, Dir.glob(pat, &early)
def lambda(*) = nil
def proc(*) = nil
late = lambda { |x| x }
late_pr = proc { |x| x }
p late.inspect, late_pr.inspect, Dir.glob(pat, &late).size, Dir.glob(pat, &late_pr).size
File.delete(path)
File.delete(File.join(dir, "g.txt"))
Dir.rmdir(dir)
