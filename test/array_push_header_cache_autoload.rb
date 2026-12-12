# A push whose argument reads a constant an autoload registered, in a loop
# that stores into another array: the read runs no code of the file (it
# loaded where the autoload registered it), and the store reaches the array.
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
