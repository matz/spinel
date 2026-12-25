# A block parameter whose producer hands it a value of no type yet holds
# that value boxed: a `<<` on it that never runs does not make it an Array
# (the index of each_with_index over a Hash, the value a user Array#fill
# calls its block with). A push that runs still widens a typed one.
p({ "a" => 1, "b" => 2 }.each_with_index.map { |(k, v), i| i << ["a"] if ARGV.size > 99; [k, v, i] })

class Array
  def fill(*a, &b) = b ? b.call(5) : :no_block
end
p [1, 2].fill { |i| i << { "k" => 1 } if ARGV.size > 99; i + 1 }

[[[1, 2], [3]]].each { |(m, n), o| o << "s"; p [m, n, o] }
[[[1, 2], [3]]].each { |(m, n), o| o << 4; p o }
