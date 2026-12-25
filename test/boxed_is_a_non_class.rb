# is_a?, kind_of? and instance_of? of a boxed value raise for an argument that is no class, a keyword hash among them.
class Alternate
  def update(options)
  end
end
s = +"new"
[{ a: "old" }, Alternate.new].each do |h|
  h.send([:update, :itself][ARGV.size], a: s) { |_, old, value| value << "?"; old }
end
p s

def t
  p yield
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
[{ a: "old" }, Alternate.new, 3, nil].each do |h|
  t { h.is_a?(a: 3) }
  t { h.kind_of?(a: 3) }
  t { h.instance_of?(a: 3) }
  t { h.is_a?({ a: 3 }) }
  t { h.is_a?("Hash") }
  t { h.instance_of?("Hash") }
  t { h.is_a?([3, :a][ARGV.size]) }
  t { h.is_a?([Hash, :a][ARGV.size]) }
  t { h.instance_of?([Alternate, :a][ARGV.size]) }
  t { h.eql?(a: "old") }
  t { h.equal?(a: "old") }
end
