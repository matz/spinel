# ARGV is a plain Array: a program may store any value into it, and a name
# that holds it (a local, a parameter, an ivar) holds that one Array. Run
# with `x y test/argf_input.txt`. Before, `ARGV[3] ||= 5` dropped the store
# (ARGV read [nil, nil, nil, nil] with no arguments), the plain stores were
# refused at compile time, and a store through a local went to a copy.
file = ARGV.pop
ARGV[3] ||= 5
ARGV << :sym
ARGV.push(1.5)
ARGV[0] = [1]
p ARGV
a = ARGV
a[1] = 9
p ARGV
def add(arr) = arr << 7
add(ARGV)
class Holder
  def initialize(arr) = @arr = arr
  def put = @arr.push(:k)
end
Holder.new(ARGV).put
p ARGV
p ARGV.map(&:class)
# ARGF takes its files off the same Array
ARGV.clear
ARGV.unshift(file)
p ARGF.read
p ARGV
ARGV.unshift(5)
begin
  gets
rescue TypeError => e
  p e.message
end
