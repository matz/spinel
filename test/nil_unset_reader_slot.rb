# An attr_reader whose instance variable initialize never writes, or writes
# only with instance_variable_set: a method on the nil raises NoMethodError,
# on a receiver of a known class and on a boxed one.
class Pt
  attr_accessor :x
  def initialize(x) = @x = x
  def num = 3
  def add(a, b = 1) = a + b
  def each_twice = (yield 1; yield 2; self)
end

class NoReader; end

class Late
  attr_accessor :pt
  def initialize(i) = @q = i
  def go = (@pt = Pt.new(4) if @q > 0; self)
end

class BySet
  attr_reader :pt
  def initialize(i)
    @pt = nil
    instance_variable_set(:@pt, Pt.new(5)) if i > 0
  end
end

class Always
  attr_reader :pt
  def initialize = @pt = Pt.new(6)
end

def try
  p yield
rescue NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

$calls = 0
def count = $calls += 1

[0, 1].each do |i|
  h = Late.new(i).go
  try { h.pt.num }
  try { h.pt.x }
  try { h.pt.add(count) }
  try { s = 0; h.pt.each_twice { |v| s += v }; s }
  try { h.pt.x = 9; h.pt.x }
  try { h.pt&.num }
  try { h.pt ? h.pt.num : :none }
  try { q = h.pt; q.num }
  g = BySet.new(i)
  try { g.pt.num }
  try { g.pt.add(1, 2) }
  try { h.pt.nil? }
  try { h.pt == nil }
end
p $calls

[Late.new(0), Late.new(1).go, NoReader.new].each { |h| try { h.pt.num } }
[BySet.new(0), BySet.new(1), Always.new].each { |h| try { h.pt.x } }

h = Late.new(0)
try { h.pt.num }
h.pt = Pt.new(7)
try { h.pt.x }
