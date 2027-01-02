x = [["a", "a"], 1]
x[0].tally.each { |k, n| p [k, n] }
x[0].tally.each_with_index { |pair, i| p [pair, i] }
x[0].tally({"a" => 1}).each { |k, n| p [k, n] }
x[0].minmax.each { |s| p s }
x[0].grep(/a/).each { |s| p s }
x[0].grep_v(/z/).each { |s| p s }
p x[0].map.each { |s| s.upcase }

class Custom
  def tally = { custom: 4 }
end
def show(items)
  items.tally.each { |k, n| p [k, n] }
end
show([:red, :blue, :red])
show(Custom.new)
