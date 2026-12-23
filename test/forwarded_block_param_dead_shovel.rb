# A block handed through `&block` to public_send: its parameter's values come
# from the run time's call, so a `<<` on it (dead or live) does not make the
# parameter an Array.
class Object
  def try(*args, &block) = public_send(*args, &block)
  def try2(m, &block) = public_send(m, &block)
end
p [3, 1].try(:map) { |x| ARGV.size > 99 && (x << 1.0); x + 1 }
p [3, 1].try(:map) { |x| ARGV.size > 99 && (x << "s"); x + 1 }
p [3, 1].try2(:map) { |x| ARGV.size > 99 && (x << 1.0); x + 1 }
p [[1], [2]].try(:map) { |x| x << 3; x.size }
p [3, 1].try(:map) { |x| x << 1 }
p [+"a", +"b"].try(:map) { |x| x << "!" }

class Box
  def initialize = @rows = [[1], [2]]
  def each_row(&blk) = @rows.each(&blk)
  attr_reader :rows
end
b = Box.new
b.each_row { |r| r << 9 }
p b.rows
