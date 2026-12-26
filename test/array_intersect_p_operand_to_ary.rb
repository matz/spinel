# Array#intersect? converts its operand by to_ary, and raises TypeError for one that is no Array.
class C
  def to_ary
    puts "conv"
    Array.new(3) { |i| "k#{i}" }
  end
end
def a = (puts "recv"; ["k2".dup, "z"])
p a.intersect?(C.new)
p a.intersect?(["k2"])
x = ARGV.empty? ? nil : [1]
begin; p x.intersect?([1]); rescue NoMethodError => e; puts e.message; end
begin; p [1].intersect?(x); rescue TypeError => e; puts e.message; end
p [1, 2].intersect?([2.0])
p [1, 2].intersect?(["a", 2])
v = [[1, 2], 3]
p v[0].intersect?([2])
begin; p v[0].intersect?(v[1]); rescue TypeError => e; puts e.message; end
p [].intersect?([])
begin; p [].intersect?(nil); rescue TypeError => e; puts e.message; end
begin; p [1].intersect?(1..3); rescue TypeError => e; puts e.message; end
