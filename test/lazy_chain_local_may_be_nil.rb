# A lazy chain held in a local that may be nil: the chain is forced where
# the local is read, as it is in a local written once, and a read while
# the local is nil makes the first call on nil.

u = +"w"
e = [u].lazy
e = nil if ARGV.size > 99
p e.map { |x| x + "!" }.to_a

e2 = [1, 2, 3].lazy.map { |v| v * 2 }
e2 = nil if ARGV.size > 99
p e2.first(2)
p e2.select(&:even?).to_a
p e2.each { |v| print v, " " }

e3 = (1..).lazy.select(&:odd?)
e3 = nil if ARGV.size > 99
p e3.first(3)
p e3.map { |v| v * 10 }.take(2).to_a

e4 = [u].lazy.filter_map { |x| x.upcase }
e4 = nil if ARGV.empty?
p e4.nil?, !e4
p(e4 && e4.first)
p(e4 ? e4.to_a : :none)
begin
  e4.to_a
rescue NoMethodError => ex
  p ex.message
end
begin
  e4.map { |x| x }.first
rescue NoMethodError => ex
  p ex.message
end

e5 = nil
e5 = [3, 4].lazy.reject(&:odd?) if ARGV.size < 99
p e5.to_a unless e5.nil?

def evens(xs, off)
  l = xs.lazy.select(&:even?)
  l = nil if off
  l ? l.first(2) : []
end
p evens([1, 2, 4, 6], false), evens([2], true)
