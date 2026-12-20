# A local an empty `[]` is or-written into beside an object of the
# program's holds either, boxed.
class C; end
h = nil
[7].each { |x| (h ||= []) << x }
h = C.new if ARGV.size > 99
p h&.first
g = nil
g = C.new if ARGV.size > 99
g ||= {}
g[:a] = 1
p g
