# each_pair with no block on a Struct read out of an Array, as the value of a
# block: the call was typed as the Struct, which is what its block form
# answers, and raised LocalJumpError. (Only with one Struct class in use: the
# answers of two already made the call a boxed one.)
S = Struct.new(:a, :b) do
  def total = a + b
end
def boxed(v) = [v, 1][0]
def show(name)
  puts "#{name}: #{yield.inspect}"
end
show("next") { boxed(S.new(1, 2)).each_pair.next }
show("to_a") { boxed(S.new(1, 2)).each_pair.to_a }
show("class") { boxed(S.new(1, 2)).each_pair.class }
show("size") { boxed(S.new(1, 2)).each_pair.size }
show("local") { e = boxed(S.new(1, 2)).each_pair; [e.next, e.next] }
show("with_index") { boxed(S.new(1, 2)).each_pair.with_index.to_a }
show("a Hash") { boxed({k: 1}).each_pair.next }

def pairs(v) = v.each_pair
show("of a method") { pairs(boxed(S.new(3, 4))).next }

# with a block it answers the Struct
seen = []
show("block") { boxed(S.new(1, 2)).each_pair { |k, v| seen << [k, v] } }
p seen
