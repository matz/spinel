# A reopening of Array that defines its own each, beside an Array.new the
# program calls (anywhere): the program's each runs, Array.new answers its
# Array, and a splat of a value that may be an Array still converts it.
class Array
  def each
    yield self[0]
  end
end
[3].each { |e| p e }
p Array.new
p Array.new(2)
k = nil
while ARGV.size > 99 do k = Array.new(); break end
p k
x = [[1, 2], 5][ARGV.size]
p [*x]
