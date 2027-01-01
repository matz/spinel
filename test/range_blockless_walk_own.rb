# A program's own Range#partition and Enumerable#filter_map answer the blockless call and its each.
class Range
  def partition = block_given? ? :mine : [:none]
end
module Enumerable
  def filter_map = block_given? ? [yield(7)] : [1, 2]
end
p((1..4).partition.each { |x| p x })
p((1..4).filter_map.each { |x| p x })
p((1..4).min_by.each { |x| -x })
