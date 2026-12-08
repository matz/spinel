# A `return` in the block of `new` on a Class value that may be Array or
# Hash returns from the method around the call, as it does for Array.new
# and Hash.new, beside a class whose initialize yields; out of a method
# that has returned it raises LocalJumpError.

class Y0
  def initialize(n) = @v = yield(n)
end
def ret_array
  a = [Array, Y0].first.new(3) { |i| return :ret if i == 1; i }
  p a
  :end
end
p ret_array
def ret_plain
  [Array, String].first.new(3) { return :plain }
  :end
end
p ret_plain
def ret_hash
  h = [Hash, String].first.new { |hh, k| return :hash }
  h[:a]
  :end
end
p ret_hash
def orphan = [Hash, String].first.new { |h, k| return 1 }
begin
  orphan[:a]
rescue LocalJumpError => e
  puts "LocalJumpError: #{e.message}"
end
