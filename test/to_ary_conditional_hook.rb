class Yes; end
class Yes
  def to_ary = [1, 2]
end if ARGV.size < 5

class No; end
class No
  def to_ary = [3, 4]
end if ARGV.size > 5

y = Yes.new
n = No.new
p [[y]].flatten.size, [y].flatten.size, [[n]].flatten.size, [n].flatten.size
p [[n]].flatten(1).size, [[y]].flatten(1).size
p Array(y).size, Array(n).size
p [*y].size, [*n].size
p [0].concat(y), [0].concat([n]).size
p [1, 2].zip(y).size, [1, 2].zip([n, n]).flatten.size
p [1, 2].product(y).size
p [1].product(n) rescue p $!.class
p [1].product([3], n) rescue p $!.class
a, b = n
p a.equal?(n), b

# the Array operators take the object for no Array where the branch did not run
class Later; end
class Later; def to_ary = [1, 2]; end if ARGV.size > 5
def refused = (yield rescue $!.class)
later = ARGV.empty? ? Later.new : [9]
p refused { [0] + later }, refused { [0].concat(later) }, refused { [0] & later }, refused { [0] - later }
p refused { [0].replace(later) }
