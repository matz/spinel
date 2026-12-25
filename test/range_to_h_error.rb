# spinel: int64
# to_h without a block: an Integer Range has no pairs, and only Array's message names an index
def msg
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
msg { (1..2).to_h }
msg { (1...1).to_h }
msg { (1..).to_h }
msg { (..3).to_h }
msg { (9223372036854775807...).to_h }
r = 3..5
msg { r.to_h }
msg { ("a".."b").to_h }
msg { (1..2).each.to_h }
msg { (1..2).map.to_h }
msg { [:a].each.to_h }
msg { [nil].each.to_h }
msg { [[1, 2, 3]].each.to_h }
msg { [1].to_h }
msg { [[1, 2, 3]].to_h }
msg { (1..2).each.to_a.to_h }
class Two
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
msg { Two.new.to_h }
msg { (1..2).each_with_index.to_h }
msg { (1..4).each_slice(2).to_h }
msg { (1..2).to_h { |x| [x, x * 2] } }
