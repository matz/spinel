# A setter called on a value of any class that has none: the NoMethodError's
# args hold the value given.
class A
  attr_accessor :only, :text, :list, :rate
end
Pt = Struct.new(:member)
class Object
  def set_only(v) = self.only = v
end
class Other; end

def try
  yield
  puts "set"
rescue NoMethodError => e
  p e.name, e.args, e.receiver.class
end

[A.new, 3, nil, Other.new].each do |x|
  try { x.only = 5 }
  try { x.only = nil }
  try { x.text = "a" + "b" }
  try { x.list = [1, 2] }
  try { x.list = [] }
  try { x.rate = 1.5 }
  try { x.only = [7, nil].last }
  try { x.only = :sym }
  try { x.only = { k: 1 } }
  try { x.send(:only=, 6) }
end
[Pt.new(1), "s"].each { |x| try { x.member = "m" } }
try { Other.new.set_only(8) }

# the value of the assignment used, a multiple assignment, and an object whose
# class has none where a subclass has
[A.new, 3].each do |x|
  try { p(x.only = 5) }
  try { p(x.text = "c" + "d") }
  try { x.only, x.rate = 1, 2.5 }
  try { x.text, _ = ["e", "f"] }
end
class Base; end
class Sub < Base
  attr_accessor :deep
end
def pick(n) = n == 0 ? Base.new : Sub.new
[0, 1].each do |n|
  o = pick(n)
  try { o.deep = 9 }
  try { o.deep = "g" }
  try { o.deep = nil }
end
def deep_on(b) = b.deep = 4
try { deep_on(Base.new) }
try { deep_on(Sub.new) }
