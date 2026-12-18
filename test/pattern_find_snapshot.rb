# A later matcher rewrites the inner array in place.
class Two
  def self.===(v) = v == 2
end
class Swap
  def self.===(v)
    $outer[0][0] = 8
    $outer[0][1] = 9
    $outer[0][2] = 7
    true
  end
end
$outer = [[1, 2, 3], 4]
case $outer
in [[*head, Two => value, *tail], Swap]
  p head, value, tail
else
  puts "no"
end

# A numeric array gap remains nil through the matcher and its binding.
class Gap
  def ===(v) = v.nil?
end
m = Gap.new
a = [2]
a[2] = 3
case a
in [*x, ^m => n, *y]
  p x, n, y
else
  p :missing
end
