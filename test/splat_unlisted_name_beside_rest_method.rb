# t.zip(*a) and t.find_index(*a) where a class of the program has a method of the name that takes a rest:
# every other receiver still takes the builtin's, by the count the list has at run time.
class Own
  def zip(*r) = [:zip, r]
  def find_index(*r) = [:find_index, r]
end
class List
  include Enumerable
  def initialize(*v) = @v = v
  def each(&b) = (@v.each(&b); self)
end
def zipped(t, *a) = t.zip(*a)
def found(t, *a) = t.find_index(*a)
def try
  p yield
rescue NoMethodError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
class Under < Own; end

[Own.new, Under.new, List.new(4, 5), [4, 5], { 1 => 2 }, 1..3, [6, 7].each].each do |t|
  try { zipped(t) }
  try { zipped(t, [1, 2]) }
  try { zipped(t, [1], [2, 3]) }
  try { zipped(t, [1], [2], [3]) }
  try { found(t, 5) }
  try { found(t, [1, 2]) }
end
[nil, 3, :a].each do |t|
  try { zipped(t, [1]) }
  try { found(t, 1) }
end
try { found([4, 5], 1, 2) }
# a class's own method takes a list of any length
p zipped(Own.new, 1, 2, 3, 4, 5, 6)
