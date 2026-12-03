# A class-level ivar a Data.define / Struct.new / Class.new block sets is the
# one its class methods read and write, when the constant holding the class
# is initialized from a value widened with nil or another kind.
D = (w = Data.define(:a) do
  @made = 0
  def self.made = @made
  def self.count = @made += 1
end; w = nil if ARGV.size > 99; w)
D.count
p D.made

def pick(x) = x
E = pick(Data.define(:a) do
  @made = 0
  def self.made = @made
  def self.count = @made += 1
end)
E.count
p E.made

F = [Data.define(:a) do
  @made = 0
  def self.made = @made
  def self.count = @made += 1
end].first
F.count
F.count
p F.made

G = (ARGV.size > 99 ? nil : Data.define(:a) do
  @made = 0
  def self.made = @made
  def self.count = @made += 1
end)
G.count
p G.made

H = (w = Struct.new(:a) do
  @made = 0
  def self.made = @made
  def self.count = @made += 1
end; w = 1 if ARGV.size > 99; w)
H.count
p H.made

C = (w = Class.new do
  @made = 5
  def self.made = @made
  def self.count = @made += 1
end; w = nil if ARGV.size > 99; w)
C.count
p C.made

x = D
x = nil if ARGV.size > 99
x.count
p x.made
p D.made
