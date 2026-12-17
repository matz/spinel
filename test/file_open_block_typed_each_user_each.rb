# A typed Array's `each` inside File.open's block, in a program whose own
# class has a yielding `each`. The receiver can hold no object of that
# class (its class facts say so), so the inner block is spliced, and the
# File.open block, which the inner block reads `f` from, stays inline. It
# was wrapped as a Proc called with a boxed File, and its value came back
# through a conversion from a boxed Array (infer-test checks the C has no
# Proc call).
require "tmpdir"

class Counter
  def initialize(n) = @n = n

  def each
    i = 0
    while i < @n
      yield i
      i += 1
    end
  end
end

def write_values(path, values)
  File.open(path, "w") do |f|
    values.each { |v| f.puts v.to_s }
  end
  0
end

Counter.new(3).each { |i| p i }
path = File.join(Dir.tmpdir, "spinel_fobte_#{Process.pid}.txt")
write_values(path, [0.5, 1.25])
puts File.read(path)
File.delete(path)
