# A push whose argument is a constant read that autoloads runs the loaded
# file's code, which can change another array the loop holds: the loop
# keeps that array's header out of the cache. The first read of Pushed
# loads the file that empties $pushed_into, so the store b[0] = i reaches
# the emptied array.
autoload :Pushed, File.join(__dir__, "array_push_header_cache_autoload", "pushed.rb")
$pushed_into = [7]

def fill(n)
  a = []
  b = $pushed_into
  n.times do |i|
    a << Pushed
    b[0] = i
  end
  [a.size, b, $pushed_into.size]
end

p fill(5)
