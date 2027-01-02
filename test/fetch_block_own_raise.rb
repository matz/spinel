# A raise that is not Kernel's gives fetch's block a value.
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
class A
  def raise(m) = "own #{m}"
  def go(h, k) = h.fetch(k) { raise "q" }
  def ar(a, k) = a.fetch(k) { raise "q" }
end
t { A.new.go({ 1 => 2 }, 1) }
t { A.new.go({ 1 => 2 }, 5) }
t { A.new.ar([1], 5) }

# ...one the self of an instance_eval block defines
class E
  def raise(m) = "own #{m}"
  def initialize = @h = { 1 => 2 }
  attr_reader :h
end
q = { 1 => 2 }
t { E.new.instance_eval { q.fetch(5) { raise "q" } } }
t { E.new.instance_eval { @h.fetch(5) { raise "q" } } }
S = Struct.new(:abort)
t { S.new("sa").instance_eval { q.fetch(5) { abort } } }

# ...one a subclass defines
class B
  def go(h) = h.fetch(5) { raise "q" }
end
class C < B
  def raise(m) = "sub #{m}"
end
t { B.new.go({ 1 => 2 }) }
t { C.new.go({ 1 => 2 }) }

# ...one method_missing answers
class P
  undef_method :raise
  def method_missing(n, *a) = "mm #{n}"
  def respond_to_missing?(*) = true
  def g(h) = h.fetch(5) { raise "q" }
end
t { P.new.g({ 1 => 2 }) }

# ...one of a block that is yielded to and run by instance_eval both
class Quiet
  def raise(m) = nil
end
def both(o, f, &b) = f ? o.instance_eval(&b) : yield
t { both(Quiet.new, true) { q.fetch(5) { raise "q" } } }
t { both(Quiet.new, true) { [1].fetch(5) { raise "q" } }.nil? }
t { both(Quiet.new, false) { q.fetch(5) { raise "yielded" } } }
