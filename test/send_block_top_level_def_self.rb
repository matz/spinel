# A send with a block runs a top-level def by a bare call only where that call finds the def.
def twice(x) = yield(x)
def self.once(x) = yield(x * 7)
def once(x) = yield(x)
class A
  def go = 5.send(:twice, 1) { |v| p [self.class, v] }
end
class B
  attr_reader :once
  def go = 5.send(:twice, 2) { |v| p v }
end
A.new.go
B.new.go
"s".instance_eval { 5.send(:twice, 3) { |v| p v } }
def kw(a, k: 2) = yield(a, k)
nil.send(:kw, 1) { |a, k| p [a, k] }
