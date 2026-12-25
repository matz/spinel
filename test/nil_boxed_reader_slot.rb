# An attr_reader called on a boxed receiver: the slot is nil in one object and
# holds an object in another, and a method on the nil raises NoMethodError.
class Pt
  attr_reader :x, :next_pt
  attr_accessor :tag
  def initialize(x, n = nil) = (@x = x; @next_pt = n; @tag = nil)
  def num = 3
  def add(a, b = 1) = a + b
  def each_twice = (yield 1; yield 2; self)
  def to_s = "pt"
end
class Sub < Pt; end
class Q
  attr_reader :pt, :sure
  attr_accessor :slot
  def initialize(i)
    @pt = i > 0 ? Pt.new(4, Pt.new(5)) : nil
    @slot = i > 0 ? Pt.new(6) : nil
    @sure = Pt.new(7)
  end
end
class Both
  attr_reader :pt, :sure
  attr_accessor :slot
  def initialize = (@pt = Pt.new(8); @slot = Pt.new(9); @sure = Pt.new(10))
end
class NoReader; def initialize = @r = 1; end
def try
  p yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

def run(h)
  try { h.pt.num }
  try { h.pt.x }
  try { h.pt.add(1) }
  try { h.pt.add(1, 5) }
  try { s = 0; h.pt.each_twice { |v| s += v }; s }
  try { h.pt&.x }
  try { h.pt&.add(2) }
  try { h.pt.next_pt.x }
  try { h.pt.next_pt.next_pt.x }
  try { h.pt&.next_pt&.x }
  try { h.pt.tag = 5; h.pt.tag }
  try { h.pt&.tag = 6 }
  try { h.slot.x }
  try { h.slot = nil; h.slot.num }
  try { h.slot = Pt.new(11); h.slot.num }
  try { h.sure.x + h.sure.num }
  try { h.pt.nil? }
  try { h.pt.to_s }
  try { h.pt == nil }
  try { h.pt ? h.pt.x : :none }
end

# one class has no such reader
[Q.new(0), Q.new(1), NoReader.new].each { |h| run(h) }
# both classes have it
[Q.new(0), Both.new].each { |h| run(h) }
# never nil
[Both.new, Both.new].each { |h| p h.sure.num + h.sure.x }
