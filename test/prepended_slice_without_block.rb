# A method prepended to Array hands slice_when and chunk_while a block it may not have, and answers an Array.
module OwnSlices
  def slice_when(*a, &b) = [:own, super(*a, &b)]
  def chunk_while(*a, &b) = [:kept, super(*a, &b)]
end
class Array; prepend OwnSlices; end
def try = (yield rescue [$!.class, $!.message])

[[1, 2, 4], "s", 1..3, nil].each do |v|
  p try { v.slice_when }
  p try { v.chunk_while }
end
[[1, 2, 4], "s"].each do |v|
  p try { v.slice_when { |a, b| b > a + 1 }.first }
  p try { v.slice_when { |a, b| b > a + 1 }.last.to_a }
  p try { v.chunk_while { |a, b| b == a + 1 }.last.to_a }
end
p try { [3, 4].slice_when }, try { [3, 4].chunk_while }
p [3, 4, 6].chunk_while { |a, b| b == a + 1 }.last.to_a
