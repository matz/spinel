require_relative "aryremove"
numbers = [1, 2, 3, 2]
p AryRemove.drop(2) { numbers }
p numbers
p AryRemove.drop("b") { %w[a b c b] }
p AryRemove.drop(2.0) { [1, 2] }
p AryRemove.drop(2) { [2.0, 3.0] }
begin
  AryRemove.drop(1) { [1, 2].freeze }
rescue FrozenError => e
  p e.class
end

class Named
  def to_str = "aa"
  def ==(other)
    GC.start
    other == "aa"
  end
end

p AryRemove.drop(Named.new) { %w[b a c a d].map { |s| s * 2 } }

begin
  AryRemove.drop(2) { [1, 2].freeze }
rescue FrozenError => e
  p e.class
end
