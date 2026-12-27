# A block parameter the block uses as a general Array (`a << []`), handed
# an Integer Array by a call of the proc, reads the Array it was given.
class Array
  def map(&b) = b.call([7, 8], 9)
end
[1, 2].map { |a| ARGV.each { a << [] }; p a }
[1, 2].map { |a| a << [] if ARGV.size > 9; p a }
pr = proc { |a| a << "s"; a }
p pr.call([1, 2])
