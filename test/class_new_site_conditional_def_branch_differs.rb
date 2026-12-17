# spinel: not-cruby -- an evaluation taking another branch raises where CRuby makes a class without the def; the .expected is authored
# The classes one Class.new site makes share which branch of a def under a
# condition ran: an evaluation whose condition takes the same branch
# answers as the first, and one that takes another raises
# NotImplementedError there.
Flag = []
def make = Class.new do
  if Flag.empty?
    def m = 1
  elsif Flag.size > 5
    def m = 2
  end
  def k = :k
end
a = make
b = make
p a == b
p a.new.m, b.new.k
Flag << 1
begin
  make
  p :no_raise
rescue NotImplementedError => e
  p e.class
  p e.message.include?("def m")
end
