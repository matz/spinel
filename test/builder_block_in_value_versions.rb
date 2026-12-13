# A Struct.new or Data.define block written in a value (an argument, an Array
# element, a receiver) is its class's body, run where its statement runs: a
# def self.new there answers the class's constructor, its attrs, aliases and
# private section apply from that statement on. Under a condition the run
# decides, its forms still stand on every instance: the block runs as the
# call makes the class.
p Struct.new(:b) { def self.new(*a) = [:inline, *a] }.new(1)
D = [Struct.new(:a) { def self.new(*a) = [:c, *a] }].first
p D.new(1)
E = [Data.define(:x) do
  attr_accessor :note
  alias_method :y, :x
  private
  def hid = x * 2
  public
  def show = hid + 1
end].first
e = E.new(x: 3)
p e.y, e.show, (e.hid rescue $!.class)
both = [Struct.new(:p) { def self.new(*a) = :one }, Struct.new(:q) { def self.new(*a) = :two }]
p both.map { |k| k.new(1) }
z = (false && Struct.new(:w) { def self.new(*a) = :never })
p z
F = (true && Struct.new(:w) { def self.new(*a) = :maybe })
p F.new(1)
# ...and under a condition, where a later call of the statement reaches it
p((Struct.new(:a) { def self.z = :y } if ARGV.empty?)&.z)
p((ARGV.empty? ? Struct.new(:a) { def self.new(*a) = :v } : nil)&.new(1))
p((Data.define(:b) { def self.z = :d } unless ARGV.size > 9)&.z)
2.times { |i| p Struct.new(:a) { def self.new(*a) = [:blk, *a] }.new(i) }
# a class method one builder block defines is no other class's before it runs
G = Data.define(:a) do
  @made = 0
  def self.made = @made
  def self.count = @made += 1
end
def pick(x) = x
H = pick(Data.define(:a) do
  @made = 0
  def self.made = @made
  def self.count = @made += 1
end)
H.count
p H.made, G.made
p((ARGV.empty? ? Struct.new(:x) { alias_method :y, :x } : nil)&.new(7)&.y)
p((ARGV.empty? ? Data.define(:x) { alias y x } : nil)&.new(x: 8)&.y)
p((ARGV.empty? && Struct.new(:x) { def w = x + 1; alias_method :z, :w })&.new(9)&.z)
k = (Struct.new(:x) { alias_method :y=, :x=; attr_reader :t } if ARGV.empty?)
p k&.new(1)&.tap { |o| o.y = 10 }&.x
