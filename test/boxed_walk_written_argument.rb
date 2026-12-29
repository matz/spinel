# A walk written with an argument beside its block argument, on a receiver of
# more than one type: the argument is read, or refused where the walk takes none.
def answer
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

same = [proc { |x| x }, 1][0]
receivers = [[1, 2], { a: 1 }, 1..2, "ab", :s]

receivers.each do |r|
  answer { r.sum(1, &same) }
  answer { r.any?(1, &same) }
  answer { r.all?(1, &same) }
  answer { r.each(7, &same) }
  answer { r.map(7, &same) }
  answer { r.select(7, &same) }
  answer { r.reject(7, &same) }
  answer { r.uniq(7, &same) }
  answer { r.each_with_index(7, &same) }
  answer { r.send([:map][0], 7, &same) }
end
receivers.first(3).each { |r| answer { r.count(1, &same) } }

# a Symbol, a lambda, and nil, which is no block
name = [:to_s, 1][0]
strict = [lambda { |x| x }, 1][0]
none = [nil, 1][0]
receivers.first(3).each do |r|
  answer { r.sum("", &name) }
  answer { r.sum(1, &strict) }
  answer { r.count(1, &none) }
  answer { r.map(7, &none) }
end

# the method's own block, given and not
def total(r, from, &block) = r.sum(from, &block)
[[1, 2], 1..3].each { |r| p total(r, 10) { |x| x * 2 }, total(r, 10) }

# the receiver, the argument and the block argument run once, in order
def noted(name, value) = (puts name; value)
[[1, 2], 1..2].each { |r| p noted("receiver", r).sum(noted("argument", 1), &noted("block", same)) }

# a class's own method takes the argument, where an Array's refuses it
class Scale
  def find_all(from, &block) = [from, block.call(3)]
end
[[1, 2], Scale.new].each do |r|
  p r.find_all(1, &same)
rescue ArgumentError, NoMethodError
  puts "refused"
end
