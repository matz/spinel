# a program's own Enumerable method answers a call whose block may leave, on a receiver that is a Range or not
module Enumerable
  def each_slice(n) = [:own_slice, n]
  def each_cons(n) = [:own_cons, n]
  def sort_by = [:own_sort_by]
end
[1..4, 2.., "a"..].each do |r|
  p r.each_slice(2) { |x| break x }
  p r.each_cons(2) { |x| break x }
  p r.sort_by { |x| break x }
end
[1..4, [1, 2]].each do |r|
  p r.each_slice(2) { |x| break x }
  p r.each_cons(2) { |x| break x }
  p r.sort_by { |x| break x }
end
