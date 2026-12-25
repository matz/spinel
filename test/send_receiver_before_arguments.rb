# A send by a name the run gives reads its receiver before its name and its
# arguments run, and runs each argument once, as a call written out does.
class Box
  attr_reader :id
  def initialize(id) = @id = id
  def one(a) = [@id, a]
  def two(a, b) = [@id, a, b]
  def any(*a, k: 0, &b) = [@id, a, k, b ? b.call : nil]
  private def hid(a) = [:hid, @id, a]
end
class Miss
  attr_reader :id
  def initialize(id) = @id = id
  def two(a, b) = [@id, a, b]
  private def hid(a) = [:hid, @id, a]
  def method_missing(name, *a, **k, &b) = [:missing, @id, name, a, k, b ? b.call : nil]
  def respond_to_missing?(*) = true
end

def t(label)
  puts "#{label}: #{yield.inspect}"
rescue RuntimeError, NoMethodError => e
  puts "#{label}: #{e.class}#{" #{e.receiver.id}" if e.is_a?(NoMethodError)}"
end
def note(v) = (print "<", v, ">"; v)
def boom = raise("boom")

# a local
%w[one].each do |n|
  r = Box.new(1); t("send int") { r.send(n, (r = Box.new(2); 5)) }
  r = Box.new(1); t("send str") { r.send(n, (r = Box.new(2); "x" * 3)) }
  r = Box.new(1); t("public_send") { r.public_send(n, (r = Box.new(2); "x" * 3)) }
  r = Box.new(1); t("__send__") { r.__send__(n, (r = Box.new(2); [1])) }
  r = Box.new(1); t("safe") { r&.send(n, (r = Box.new(2); "x" * 3)) }
  r = Box.new(1); t("name") { r.send((r = Box.new(2); n), "x" * 3) }
end
%w[two].each do |n|
  r = Box.new(1); t("first") { r.send(n, (r = Box.new(2); "x" * 3), [2]) }
  r = Box.new(1); t("second") { r.send(n, "y" * 2, (r = Box.new(2); "x" * 3)) }
  r = Box.new(1); t("raise") { r.send(n, (r = Box.new(2); "x" * 3), boom) }
  t("rebound") { r.id }
end
%w[any].each do |n|
  r = Box.new(1); t("splat") { r.send(n, *(r = Box.new(2); ["x" * 3, 4])) }
  r = Box.new(1); t("keyword") { r.send(n, "a" * 2, k: (r = Box.new(2); "x" * 3)) }
  r = Box.new(1); t("block argument") { r.send(n, "a" * 2, &(r = Box.new(2); -> { 7 })) }
  r = Box.new(1); t("block") { r.send(n, (r = Box.new(2); "x" * 3)) { 8 } }
end
%w[hid].each { |n| r = Box.new(1); t("refused") { r.public_send(n, (r = Box.new(2); "x" * 3)) } }
%w[none].each { |n| r = Box.new(1); t("undefined") { r.send(n, (r = Box.new(2); "x" * 3)) } }
%w[two].each do |n|
  r = Box.new(1)
  change = -> { r = Box.new(2); "s" * 2 }
  t("proc") { r.send(n, change.call, [1]) }
end

# a builtin's value
def missing(label)
  yield
rescue NoMethodError => e
  puts "#{label}: #{e.receiver.inspect}"
end
%w[+ concat].each do |n|
  a = [1]; t("array #{n}") { a.send(n, (a = [2]; [3])) }
  s = "one" + "!"; t("string #{n}") { s.send(n, (s = "two" + n; "x" * 3)) }
end
%w[+ -].each { |n| i = 1; t("integer #{n}") { i.send(n, (i = 2; 5)) } }
%w[merge].each { |n| h = {a: 1}; t("hash #{n}") { h.send(n, (h = {b: 2}; {c: 3})) } }
%w[none].each do |n|
  a = [1]; missing("array") { a.send(n, (a = [2]; "x" * 3)) }
  h = {a: 1}; missing("hash") { h.send(n, (h = {b: 2}; "x" * 3)) }
  i = 1; missing("integer") { i.send(n, (i = 2; "x" * 3)) }
  s = "one" + "!"; missing("string") { s.send(n, (s = "two" + n; "x" * 3)) }
end

# a global and an instance variable
def set_global = ($g = Box.new(2); "s" * 2)
%w[two].each { |n| $g = Box.new(1); t("global") { $g.send(n, set_global, [1]) } }
class Holder
  def initialize = @r = Box.new(1)
  def change = (@r = Box.new(2); "s" * 2)
  def go(n) = @r.send(n, change, [1])
end
%w[two].each { |n| t("ivar") { Holder.new.go(n) } }

# a receiver that may be of several classes, one with a method_missing
def pass(o, n) = o.public_send(n, note("a"), k: note(3))
def pass_splat(o, n) = o.public_send(n, *[note("a"), note(4)])
def pass_block(o, n) = o.public_send(n, note("a"), note(5)) { note(6) }
def pass_last(o, n) = o.public_send(n, note("a"), &(note(7); -> { 8 }))
def change(o, n) = o.send(n, (o = Box.new(9); "x" * 2), [2])
def change_statement(o, n)
  o.send(n, (o = Box.new(9); "x" * 2), [2])
  o.id
end
%w[hid none].each do |n|
  o = Miss.new(1)
  t("#{n} keyword") { pass(o, n) }
  t("#{n} splat") { pass_splat(o, n) }
  t("#{n} block") { pass_block(o, n) }
  t("#{n} block argument") { pass_last(o, n) }
end
%w[two none].each do |n|
  [Miss.new(1), Box.new(3)].each do |o|
    t("#{n} changed") { change(o, n) }
    t("#{n} statement") { change_statement(o, n) }
  end
end
[Box.new(3)].each { |o| t("no class") { pass_splat(o, "none") } }
