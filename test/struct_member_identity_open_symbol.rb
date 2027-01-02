# spinel: share
# In a program that reopens Symbol#==, two members that are the same Symbol,
# number, nil or object are equal before that == runs, also by the super of a
# Struct's own ==.

class Symbol
  def ==(o) = false
end
class Never
  def ==(o) = false
end
S = Struct.new(:a, :b)
Own = Struct.new(:a, :b) do
  def ==(o) = super
end
Rec = Data.define(:a, :b) do
  def ==(o) = super
end
no = Never.new
[S, Own, Rec].each do |k|
  puts "#{k} same #{k.new(:x, 2) == k.new(:x, 2)}, other #{k.new(:x, 2) == k.new(:x, 3)}"
  puts "#{k} object #{k.new(no, nil) == k.new(no, nil)}, other #{k.new(no, nil) == k.new(Never.new, nil)}"
end
puts S.new(:x, no) == S.new(:x, no), Own.new(:x, no) == Own.new(:x, no), Rec.new(:x, no) == Rec.new(:x, no)
puts Own.new(:x, "y") == Own.new(:x, "y"), Own.new(:x, "y") == Own.new(:z, "y"), :x == :x
