# The NoMethodError of a call on a value whose class the compiler does not know keeps the call's arguments
class A
  def one(x) = [x]
  def two(x, y) = [x, y]
  def opt(x, y = 2) = [x, y]
  def rest(*a) = a
  def kw(x, k: 1) = [x, k]
  def blk(x) = yield(x)
  def zero = 0
  def <=(o) = true
end
class C
  attr_accessor :z
end
def try(l)
  p [l, yield]
rescue NoMethodError => e
  p [l, e.message, e.name, e.args, e.receiver.class]
end
[A.new, 3, "s", nil, :y, [1], { a: 1 }, C.new, 1.5, C].each do |o|
  try(:int) { o.one(5) }
  try(:string) { o.one("a" + o.class.to_s) }
  try(:mixed) { o.two(1.5, [1, "b"]) }
  try(:nil) { o.two(nil, C) }
  try(:optional) { o.opt(7) }
  try(:rest) { o.rest(1, 2, 3) }
  try(:block) { o.blk(4) { |x| x + 1 } }
  try(:zero) { o.zero }
end
def call_only(x) = only(x)
class D
  def only(x) = x * 2
  def run = call_only(4)
end
p D.new.run
try(:self) { call_only(1) }
