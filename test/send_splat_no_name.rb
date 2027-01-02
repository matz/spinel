# send of a splatted list with nothing in it: no method name is given
def try
  p yield
rescue ArgumentError, TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
def go(o, *a) = o.send(*a)
def pub(o, *a) = o.public_send(*a)
def under(o, *a) = o.__send__(*a)
def blk(o, *a, &b) = o.send(*a, &b)
def kw(o, *a, **k) = o.send(*a, **k)
def list(o, a) = o.send(*a)
def two(o, a, b) = o.send(*a, *b)
class K
  def initialize(m) = @m = m
  def foo(x = 1) = [:foo, x]
  def me(*a) = send(*a)
  def held(o) = o.send(*@m)
  def self.make(*a) = send(*a)
end
k = K.new(nil)
try { go(1, :+, 2) }
try { go(1) }
try { go(k, :foo) }
try { go(k) }
try { pub(k) }
try { under("x") }
try { blk([1], :map) { |x| x + 1 } }
try { blk([1]) }
try { kw(k) }
try { list(k, []) }
try { two([3, 4], [], [:first]) }
try { two([3, 4], [], []) }
try { k.me }
try { K.make }
try { K.new(:size).held([1, 2]) }
try { K.new([]).held([1, 2]) }
try { k.held([1, 2]) }
# a list of Symbols alone, or of Strings
syms = [:size]
try { [1].send(*syms) }
syms.clear
try { [1].send(*syms) }
strs = ["size"]
try { "abc".send(*strs) }
strs.pop
try { "abc".send(*strs) }
# what is given but names nothing
try { go(1, nil) }
try { go(1, 3) }
try { list(1, [nil, 2]) }
# a list a method answers, of one type
def sizes(any) = any ? [:size] : []
def names(any)
  a = ["size"]
  a.clear unless any
  a
end
def nums = [3]
def nonums
  a = [3]
  a.clear
  a
end
def no_syms
  a = [:size]
  a.clear
  a
end
try { [1, 2].send(*sizes(true)) }
try { [1, 2].send(*sizes(false)) }
try { [1, 2].send(*names(true)) }
try { [1, 2].send(*names(false)) }
try { [1, 2].send(*no_syms) }
try { 1.send(*nums) }
try { 1.send(*nonums) }
# the name run ahead of a block argument, for &.
def list_or_nil(n) = n == 0 ? nil : [3, 4]
def maps(n) = [:map, :to_a].first(n)
def map_names(n) = ["map", "to_a"].first(n)
TO = ARGV.empty? ? :to_proc : :to_s
try { list_or_nil(0)&.send(*maps(0), &:itself.send(TO)) }
try { list_or_nil(1)&.send(*maps(0), &:itself.send(TO)) }
try { list_or_nil(1)&.send(*maps(1), &:itself.send(TO)) }
try { list_or_nil(1)&.send(*map_names(0), &:itself.send(TO)) }
try { list_or_nil(1)&.send(*map_names(1), &:succ.send(TO)) }
