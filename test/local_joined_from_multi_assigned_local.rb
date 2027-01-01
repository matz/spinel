# A local whose value comes from an arm that reads a local of a multiple assignment holds what that arm gives: a class
# test of it is not decided from the other arm. (A program with a class Dir gets such an arm for each `x[8]`.)
class Dir
end

class Own
  def self.[](key) = "own #{key}"
end

def header(value = {})
  loop { return { 8 => value } }
end

input, = [header]
data = input[8]
raise "expected a hash" unless data.is_a?(Hash)
p data

flag = ARGV.size > 3
list = flag ? ["a"] : input[8]
p list.is_a?(Hash), list.kind_of?(Array), list.instance_of?(Hash), Hash === list, list.nil?, list.respond_to?(:each_pair)
raise "not a hash" unless list.is_a?(Hash)
raise "an array" if Array === list
case list
when Array then p [:array, list]
when Hash then p [:hash, list]
end

def early(value)
  return :early unless value.is_a?(Hash)
  [:late, value]
end
p early(data), early(list)

def string(value) = value.is_a?(String) ? [:string, value] : [:other, value]

def pick(head, flag)
  first, = [head]
  if flag
    value = ["b"]
  else
    value = first[8]
  end
  joined = if flag then "s" else first[8] end
  chosen = case flag when true then [1] else first[8] end
  either = first[9] || first[8]
  rescued = begin
    first[8]
  rescue StandardError
    ["c"]
  end
  through = flag ? 1 : joined
  [value, joined, chosen, either, rescued, through].map { |v| string(v) }
end
p pick(header("text"), flag)
p pick(header([1]), flag)
p pick(header(5), flag)

[1, 2].each do |n|
  next unless list.is_a?(Hash)
  p n
end

own, = [Own]
found = flag ? ["d"] : own[8]
p found.is_a?(String), found

pair, = [[1, :two]]
second = flag ? "e" : pair[1]
puts "a symbol" if second.is_a?(Symbol)

match, = ["abc".match(/(b)/)]
group = flag ? [1] : match[1]
puts "a string" if group.is_a?(String)
p group

# the other arm a general Array or Hash
def float(value) = value.is_a?(Float) ? [:float, value] : [:other, value]
number, = [header(1.5)]
p float(flag ? [] : number[8]), float(flag ? {} : number[8])
empty = flag ? [] : number[8]
table = flag ? [[1], [2]] : number[8]
keyed = flag ? {} : number[8]
p float(empty), float(table), float(keyed)

# the arm below another call, and a local written inside the value
copied = (flag ? ["a"] : input[8]).itself
p copied.is_a?(Hash) ? [:hash, copied] : [:other, copied]
outer = inner = (flag ? [[1], [2]] : input[8])
p outer.is_a?(Hash) ? [:hash, outer] : [:other, outer], inner.is_a?(Array)
block = begin
  value = [[1], [2]]
  value = input[8] if ARGV.empty?
  value
end
p block.is_a?(Hash) ? [:hash, block] : [:other, block]

# a store of another kind into the container an arm gives
def boxed(value)
  loop { return { 8 => value } }
end

def boxed_table(value)
  loop { return { 8 => value } }
end

def add(list) = list << :added

def stores(head)
  first, = [head]
  list = first[8] || ["b"]
  list << "z"
  add(list)
  other = ARGV.empty? ? first[8] : []
  $kept = other
  $kept << 2.5
  other.each { |x| p x }
  [list, first[8]]
end
p stores(boxed([1]))

def keys(head)
  first, = [head]
  table = first[8] || { b: 2 }
  table[:n] = "z" if table.is_a?(Hash)
  $table = table
  $table[3] = nil
  table
end
p keys(boxed_table({ "a" => 1 }))

(nested, one), *rest, last = [boxed([1]), 2], 3, boxed([5])
list = nested[8] || ["b"]
list << nil
tail = ARGV.empty? ? last[8] : []
tail << "t"
p list, nested, tail, last, one, rest
