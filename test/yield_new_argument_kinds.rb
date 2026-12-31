# A yield handed to `new`, to Array.new or to a keyword, or put in a Hash literal, where the callers' blocks answer different kinds.
Result = Struct.new(:ok, :value, :error) do
  def self.try
    new(true, yield)
  rescue StandardError => e
    new(false, nil, e.message)
  end
  def self.one = self.new(yield)
end
p Result.try { 1 }, Result.try { "s" }, Result.try { [1] }, Result.try { nil }, Result.try { raise "boom" }
p Result.one { 1.5 }, Result.one { :s }

class Box
  attr_reader :v, :k
  def initialize(v, k: 0) = (@v = v; @k = k)
  def self.wrap = new(yield)
  def self.key = new(1, k: yield)
end
class Lid < Box
  def initialize(v, k: 2) = super
end
p Box.wrap { 1 }.v, Box.wrap { "s" }.v, Lid.wrap { [2] }.v, Box.key { 2 }.k, Box.key { :t }.k
def outer = Box.new(block_given? ? yield : "none")
p outer.v, outer { 3 }.v, outer { [4] }.v
def pick(first) = (first ? Box : Lid).new(yield)
p pick(true) { 1 }.v, pick(false) { "x" }.v

Opts = Struct.new(:a, :b, keyword_init: true)
def opts = Opts.new(a: yield, b: 1)
p opts { 1 }, opts { "s" }

# the elements of an Array
def build(n) = Array.new(n) { |i| yield i }
p build(2) { |i| i + 1 }, build(2) { |i| "n#{i}" }, build(2) { |i| { i => i } }, build(1) { nil }
def table(r, c) = Array.new(r) { |i| Array.new(c) { |j| yield i, j } }
p table(2, 2) { |i, j| i * j }, table(2, 2) { |i, j| "#{i}#{j}" }
def skip(n) = Array.new(n) { |i| next 0 if i == 0; yield i }
p skip(3) { |i| i }, skip(3) { |i| i.to_s }
def fill(n) = Array.new(n, yield)
p fill(2) { 1 }, fill(2) { "s" }, fill(1) { 2.5 }
class List
  def self.build(n) = new(Array.new(n) { |i| yield i })
  def initialize(xs) = @xs = xs.reverse
  def to_a = @xs
end
p List.build(3) { |i| i }.to_a, List.build(3) { |i| "n#{i}" }.to_a

# a keyword, and a Hash literal's key and value
def show(a, k: nil, **rest) = [a, k, rest]
def keyed = show(0, k: yield, z: yield)
p keyed { 1 }, keyed { "s" }
def pairs = { yield => 1, b: yield }
p pairs { 1 }, pairs { "s" }, pairs { nil }
def nested = { x: { y: yield } }
p nested { 1 }, nested { :q }
