# A keyword_init Struct given one positional value held in a slot of more
# than one type takes a Hash as its keywords, and raises for any other.
K = Struct.new(:a, :b, keyword_init: true)
h = {b: 2}
h = nil if ARGV.size > 99
p K.new(h).to_a
def id(x) = x
if ARGV.size > 99 then id("") end
p K.new(id({a: 3, b: 4})).to_a
[{a: 1}, nil, :sym, "s"].each do |v|
  begin
    p K.new(v).to_a
  rescue ArgumentError => e
    p [:arg, e.message]
  end
end
begin
  K.new({c: 1}.then { |x| ARGV.size > 99 ? 1 : x })
rescue ArgumentError => e
  p e.message
end
