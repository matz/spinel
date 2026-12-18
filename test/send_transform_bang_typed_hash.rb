# transform_keys! and transform_values! with a block, named to send at run
# time on a Hash of one key and value kind: the Hash changes in place to
# the kinds the block gives, as the call written does.
h = {a: 1, b: 2}
m = ARGV.empty? ? :transform_keys! : :keys
p h.send(m) { |k| k.to_s }
p h
g = {"x" => 1}
n = ARGV.empty? ? :transform_values! : :keys
p g.public_send(n) { |v| v.to_s * 2 }
p g
class Box
  def initialize = @h = {a: 1}
  def run(m) = @h.send(m) { |k| [k] }
  attr_reader :h
end
b = Box.new
p b.run(ARGV.empty? ? :transform_keys! : :size)
p b.h
