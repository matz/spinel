require_relative "topsend"

class Plain; end
class Own
  def twice(x) = "own #{x}"
end

def greeting = "hello"
def twice(x) = x * 2
def yielder = [yield(5), :after]

[self, Plain.new, Plain, Own.new, 3, "s", :a, nil, [1]].each do |receiver|
  p TopSend.by_symbol(receiver, :greeting)
  p TopSend.with_argument(receiver, :twice, 4)
  p TopSend.literal(receiver, 4)
  p TopSend.with_block(receiver, :yielder)
end

begin
  TopSend.by_symbol(3, :absent)
rescue NoMethodError => e
  puts e.message
end
