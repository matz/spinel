# A kernel that is the whole program (make test-host, KERNEL_PROGRAM=1): the
# binary runs the top level of this file with ARGV, and takes no script and
# calls no entry. A class body, a method and the top level call Fluxpinel,
# which starts at the first of these calls. CRuby requires
# kernel/fluxpinel_cruby.rb and runs this file for the answer of
# test/program.rb.

require_relative "../../kernel/fluxpinel"

# With "deep", the first call comes from a method some frames down: what
# Fluxpinel makes at its start stays after these frames return.
def deep(n)
  s = "pad#{n}" * 4
  return Fluxpinel.eval("$x = [1, 2, 3]; def zz = $x.map { |v| v.to_s * 3 }; zz") if n == 0
  r = deep(n - 1)
  s.size > 0 ? r : nil
end
p deep(5) if ARGV.first == "deep"

# With "threads", threads of the kernel and the top level make the first
# calls at the same time: one of them starts Fluxpinel, and the others wait
# for the end of the start.
if ARGV.first == "threads"
  ts = [1, 2, 3].map { |n| Thread.new { Fluxpinel.eval("#{n} * 10") } }
  p Fluxpinel.eval("#{ts.size + 1} * 10")
  p ts.map { |t| t.value }
end

# With "thread", a thread makes the first call and the top level waits for it.
p Thread.new { Fluxpinel.eval("$t = [5]; $t * 2") }.value if ARGV.first == "thread"

# With "session", Fluxpinel.session is the first call, before any source.
# Then two threads hold the walker lock in turn, and the top level feeds
# lines that it makes at run time: a line stays while Fluxpinel.feed waits
# for the lock.
if ARGV.first == "session"
  ses = Fluxpinel.session
  hogs = [1, 2].map { |h| Thread.new { Fluxpinel.eval("b = []; 40000.times { |j| b << j.to_s }; b.size + #{h}") } }
  rs = []
  60.times { |m| rs << Fluxpinel.feed(ses, "#{m} + #{m * 2}\n") }
  p rs.size, rs.first, rs.last, rs.all? { |r| r.start_with?("=> ") }
  p hogs.map { |t| t.value }
end

class Item
  def initialize = @h = { "name" => "pen", "price" => 3 }

  def label = "item"

  # a definition whose name the run time decides: the first call of
  # Fluxpinel with no "deep", in a class body
  Fluxpinel.eval('class Item; (ENV["FIELDS"] || "name,price").split(",").each { |n| define_method("get_#{n}") { "#{label} #{n}=#{@h[n]}" } }; end')
end

module Consts
  def pick(name) = Fluxpinel.call(self, "calc_#{name}", [])
end

class Calc
  extend Consts

  def self.calc_size = 1

  def self.calc_y = 2
end

def helper(i) = Fluxpinel.call(i, "get_" + "name", [])

i = Item.new
p helper(i), Fluxpinel.call(i, "get_" + "price", []), i.label
a = []
3000.times { |k| a << ("s#{k}" * 3) }
p a.size, a.last
p Calc.pick("size"), Calc.pick("y")
p helper(i)
p Fluxpinel.eval("zz") if ARGV.first == "deep"
p Fluxpinel.eval("self.inspect"), Fluxpinel.eval("begin; raise 'in'; rescue => e; e.message; end")
p ARGV, ARGV.all? { |s| s.frozen? }
at_exit { puts "at_exit runs" }
raise ArgumentError, "boom" if ARGV.first == "raise"
exit 3 if ARGV.first == "exit"
puts "end"
