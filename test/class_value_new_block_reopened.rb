# A block given to new on a held builtin class that the program reopens, beside a class whose initialize yields.
class Thread; end
class Fiber; end
class Array; end
class Hash; end
class Enumerator; end
class Proc; end
class Job
  def initialize(n = 1) = @v = yield(n)
  def value = @v
end
class Keep
  def initialize(n = 1, &b) = @v = b.call(n)
  def value = @v
end
Thread.report_on_exception = false

def mk(k) = k.new { 5 }
p mk(Thread).value, mk(Fiber).resume, mk(Proc).call, mk(Hash)[:a], mk(Job).value, mk(Keep).value

def bad(k) = k.new { nil + 1 }
p((bad(Thread).value rescue $!.class), (bad(Fiber).resume rescue $!.class), (bad(Job).value rescue $!.class))

def sized(k) = k.new(3) { |i| i.to_i * 2 }
p sized(Array), sized(Job).value

def walk(k) = k.new { |y| y << 1; y << 2 }
p walk(Enumerator).to_a

def writes(k)
  n = 0
  t = k.new { n += 1 }
  t.value if k == Thread
  t.resume if k == Fiber
  n
end
p writes(Thread), writes(Fiber), writes(Job)

ks = [Thread, Job, 1]
p ks[0].new { 7 }.value, ks[1].new { 8 }.value

# ...and a class method such a class has too.
class Random; end
class Regexp; end
class Both
  def self.rand(n) = "own rand #{n}"
  def self.compile(s) = "own #{s}"
end
def roll(k) = k.rand(1)
def build(k) = k.compile("a")
p roll(Random), roll(Both), build(Regexp), build(Both)
