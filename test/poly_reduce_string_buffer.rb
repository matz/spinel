# reduce over a value of unknown type, whose accumulator is a String the block
# appends to: the answer is boxed from the buffer.
def join_all(list) = list.reduce(String.new("<")) { |out, e| out << e.to_s << "," }

def pick(n) = [[1, 2], { "k" => :v }, "str", 7][n]

p join_all(pick(0))
p join_all(pick(1))
s = join_all(pick(0))
s << ">"
p s
begin
  join_all(pick(3))
rescue NoMethodError => e
  puts e.message
end
