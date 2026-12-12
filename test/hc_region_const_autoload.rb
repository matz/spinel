# A read of a constant an autoload registered, inside a loop that caches
# array headers: the read runs no code of the file (it loaded where the
# autoload registered it), and the store b[0] = i reaches the array.
autoload :Added, File.join(__dir__, "hc_region_const_autoload", "added.rb")
$added_into = [7]

def sum(n)
  s = 0
  b = $added_into
  n.times do |i|
    s += Added
    b[0] = i
  end
  [s, b, $added_into.size]
end

p sum(5)
