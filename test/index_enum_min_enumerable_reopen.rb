module Enumerable
  def min = :mine
end
def params = ["b", "a", "c", "a"]
p params.each_with_index.min { |a, b| a <=> b }
