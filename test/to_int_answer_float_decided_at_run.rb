# A to_int whose answer only the run decides: a Float, or any other value that
# is no Integer, is CRuby's TypeError and is not cut to an Integer.
class Mix
  def initialize(v) = @v = v
  def to_int = @v
end

class Late
  def to_int = ARGV.empty? ? 2.5 : 2
end

def try
  p yield
rescue TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end

try { [1, 2, 3].first(Late.new) }
try { [1, 2, 3][Late.new] }
try { "ab" * Late.new }
try { [1, 2, 3].fill(0, Late.new) }
try { [1, 2, 3].fill(0, Late.new) { 7 } }
late = Late.new
try { [1, 2, 3].take(late) }

[2, 2.0, nil, "2", 2**70].each do |v|
  try { [1, 2, 3].first(Mix.new(v)) }
end
