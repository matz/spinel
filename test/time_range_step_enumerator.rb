# A blockless Range#step over Times is an Enumerator, typed or boxed, walked
# as far as it is read.
t = Time.at(0).utc
r = (t..t + 10)
e = r.step(5)
p e.class
p e.size
p e.to_a.size
puts e.inspect
p e.next.to_i, e.next.to_i, e.peek.to_i
e.rewind
p e.next.to_i
p r.step(5).map(&:to_i)
p r.step(2.5).to_a.map(&:to_f)
p (t...t + 10).step(5).to_a.size
en = (t..).step(60)
p en.first(3).map(&:to_i), en.size
p en.lazy.map(&:to_i).select(&:even?).first(2)
p r.step(4).with_index.map { |x, i| [x.to_i, i] }
p r.step(3).each_slice(2).map { |a| a.map(&:to_i) }
p r.step(5).include?(t + 5), r.step(5).count
x = r.step(5).each { |q| print q.to_i, " " }
puts
p x == r
begin
  (..t).step(5)
rescue ArgumentError => ex
  puts ex.message
end
p (t + 10..t).step(5).to_a
p (t + 10..t).step(-5).map(&:to_i)
z = [r, 1][0]
p z.step(5).class rescue p $!.class
p z.step(5).map(&:to_i)
puts z.step(2).inspect
w = [1..6, r][ARGV.size]
p w.step(2).to_a
o = [r, 1..6][ARGV.size]
p o.step(5).to_a.size
sx = z.step("x")
p sx.class, sx.size
got = []
begin
  sx.each { |q| got << q.to_i }
rescue TypeError => ex
  puts ex.message
end
p got
