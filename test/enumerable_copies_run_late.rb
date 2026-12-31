# The compiler's copies of Enumerable's methods are left out of the analysis
# until a call runs one: each way such a call comes to be.
class Bag
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each(&b)
    @xs.each(&b)
    self
  end
end

def show(label, v) = puts("#{label}: #{v.inspect}")

words = %w[pear fig banana kiwi]
values = [words, Bag.new(*words), 3]

# a name the program holds
[:min_by, :max_by, :partition, :group_by].each do |m|
  values.first(2).each { |v| show(m, v.public_send(m) { |x| x.size }) }
end
name = ["min", "max"].last + "_by"
show("built", words.send(name) { |x| x.size })
show("built n", words.send(name, 2) { |x| x.size })
show("built range", (1..5).send("each_with_#{"index"}").to_a)

# a Method
show("method", words.method(:max_by).call { |x| x.size })
show("method n", Bag.new(*words).method(:min_by).call(2) { |x| x.size })
show("unbound", Enumerable.instance_method(:tally).bind(words).call)

# what the class says of itself
show("respond", values.map { |v| v.respond_to?(:min_by) })
show("instance_methods", Bag.instance_methods.include?(:each_with_object))
show("owner", Bag.instance_method(:find_index).owner)

# a boxed receiver
values.each do |v|
  show("boxed", v.min_by { |x| x.size })
rescue NoMethodError => e
  puts "boxed: #{e.class}"
end
