# A constant read that autoloads, inside a loop that caches array headers,
# runs the loaded file's code, which can change an array the loop holds:
# the loop keeps that array's header out of the cache. The first read of
# Added loads the file that empties $added_into, so the store b[0] = i
# reaches the emptied array.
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
