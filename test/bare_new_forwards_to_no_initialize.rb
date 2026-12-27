# `new(...)` in a class method hands on every argument, and a class with no initialize takes none
class P
  def self.fwd(...) = new(...)
  def self.sp(*a) = new(*a)
end
class Q < P; end
p P.fwd.class, Q.fwd.class, Q.sp.class
[-> { P.fwd(1) }, -> { Q.fwd(1, 2) }, -> { Q.sp(3) }, -> { P.fwd(k: 1) }].each do |f|
  f.call; puts "none"
rescue ArgumentError => e
  puts e.message
end

# the same in `class << self`, and a leading argument
class K
  class << self
    def mk(...) = new(...)
    def two(a, ...) = new(a, ...)
  end
  def initialize(a, b = 2, k: 3, &blk) = @v = [a, b, k, blk&.call]
  attr_reader :v
end
p K.mk(1).v, K.two(4, 5, k: 6).v, K.mk(1) { 9 }.v

# a builtin's constructor takes what `...` holds
class E < StandardError
  def self.mk(...) = new(...)
end
class F < E; end
p E.mk("a").message, F.mk.message, F.mk("b")
class S < Struct.new(:a, :b)
  def self.mk(...) = new(...)
end
class L < Array
  def self.mk(...) = new(...)
end
p S.mk(1, 2), L.mk(2, 0)
