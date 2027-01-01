# `def ev(o, &b) = o.instance_eval(&b)`, called on values of several classes:
# a receiverless call in the block written at the call is o's. It ran on
# main: a NameError, or a top-level method of the name without a word.
def size = :main
def ev(o, &b) = o.instance_eval(&b)
def ex(o, n, &b) = o.instance_exec(n, &b)

p ev([1, 2]) { size }, ev("s") { size }, ev({ a: 1 }) { size }
p ev([3, 1]) { sort }, ev("abc") { upcase }, ev(7) { succ }
p ex([1, 2], 1) { |i| size + i }, ex("abc", 2) { |i| size * i }
p ev([1, 2]) { [5, 6].map { |i| i + size } }

class Runner
  def size = :runner
  def run(o, &b) = o.instance_eval(&b)
  def go = [run([1, 2, 3]) { size }, run("four") { size }]
end
p Runner.new.go

# a method that runs the block on its maker's self as well keeps main's
def name = :top
def own(o) = yield
p own([1]) { name }, own("s") { size }
begin
  ev(7) { nope }
rescue NameError => e
  puts e.class
end

# a name only another class's own side answers is as undefined
class Closed
  def self.tone = 1
end
def probe(o) = o.instance_eval { tone }
def probed
  yield
rescue NameError => e
  [e.class, e.message[0, 40]]
end
p probed { probe([1]) }, probed { probe("s") }
p probed { ev([1]) { tone } }, probed { ev("s") { tone } }, ev(Closed) { tone }
