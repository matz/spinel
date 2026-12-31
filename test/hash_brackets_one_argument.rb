# Hash[x] of one argument: a Hash or a list of pairs, x's own or what its
# to_hash or to_ary answers; anything else is an odd number of arguments.
# The argument's to_h is not asked.
class ByHash
  def to_hash = { a: 1 }
  def to_ary = [[:no, 0]]
  def to_h = { no: 0 }
end

class ByPairs
  private def to_ary = [[1, 2], [3]]
end

class NoHash
  def to_hash = nil
  def to_ary = [[:n, 2]]
end

class Wrong
  def to_hash = 5
end

class OnlyToH
  def to_h = { no: 0 }
end

Point = Struct.new(:x)
class Names < Hash; end

def try
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

p Hash[ByHash.new], Hash[ByPairs.new], Hash[NoHash.new]
p Hash[*[ByHash.new]]
try { Hash[Wrong.new] }
try { Hash[OnlyToH.new] }
try { Hash[Point.new(1)] }
try { Hash[nil] }
try { Hash[1] }
try { Hash["s"] }
try { Hash[:s] }
try { Hash[1.5] }
try { Hash[1..2] }
try { Names[nil] }

# known only at run time
[ByHash.new, ByPairs.new, NoHash.new, Wrong.new, OnlyToH.new, nil, 1, [[1, 2]], { b: 2 }].each do |x|
  try { Hash[x] }
end

def copy(from = nil) = Hash[from]
p copy([[1, 2]]), copy({ a: 1 })
try { copy }
