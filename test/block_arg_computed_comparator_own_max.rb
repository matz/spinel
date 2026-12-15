# max with a computed `&` comparator in a program that reopens Array with
# its own max: the program's method runs and takes the block as written.
class Array
  def max(n, &b) = [:own_max, n, b ? :blk : :noblk]
end

cmp = proc { |a, b| a <=> b }
cbs = [cmp]
none = [nil]
p [3, 1].max(2, &cbs[0])
p [3, 1].max(2, &none[0])
p [3, 1, 2].sort(&cbs[0])
p [3, 1, 2].minmax(&cbs[0])
