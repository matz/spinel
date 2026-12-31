# The same copies, run through a method_missing, a super, an alias and a module
# mixed in after its class.
class Bag
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each(&b)
    @xs.each(&b)
    self
  end
end

class Loud < Bag
  def min_by(n = nil, &blk)
    puts "loud min_by"
    super
  end
  alias_method :least, :min_by
end

class Relay
  def initialize(to) = @to = to
  def method_missing(name, *args, &blk) = @to.respond_to?(name) ? @to.__send__(name, *args, &blk) : super
  def respond_to_missing?(name, priv = false) = @to.respond_to?(name, priv) || super
end

def show(label, v) = puts("#{label}: #{v.inspect}")

words = %w[pear fig banana kiwi]

# through method_missing
r = Relay.new(words)
show("relay", r.max_by(2) { |x| x.size })
show("relay none", r.none? { |x| x.size > 9 })
show("relay find", r.detect { |x| x.size == 3 })

# super and alias
l = Loud.new(*words)
show("super", l.min_by { |x| x.size })
show("super n", l.min_by(2) { |x| x.size })
show("alias_method", l.least { |x| x.size })

# a module mixed in later, into a class and its class side
class Late
  def each
    yield 3
    yield 1
    yield 2
  end
end
Late.include(Enumerable)
show("included", Late.new.min_by { |x| x })
class Two
  def self.each
    yield "b"
    yield "a"
  end
end
Two.extend(Enumerable)
show("extended", Two.min_by { |x| x })
show("extended find", Two.find { |x| x > "a" })

# the blockless count form, and a count that is no Integer
show("enum", words.max_by(2).each { |x| x.size })
show("enum with_index", words.min_by(2).with_index { |x, i| [x.size, i] })
[-1, "x", false].each do |n|
  words.min_by(n).each { |x| x.size }
rescue ArgumentError, TypeError => err
  puts "#{err.class}: #{err.message}"
end
