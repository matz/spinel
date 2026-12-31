# A block handed on to a builtin that leaves it unused is no bar to the
# builtin's answer where a class of the program's has a class method of
# the same name.
require "delegate"

class Own
  def self.first(*a, &b) = [:own, a, b ? b.call(1) : nil]
  def self.last(*a, &b) = [:own, a, b ? b.call(2) : nil]
  def self.compact(*a, &b) = [:own, a, b ? b.call(3) : nil]
  def self.sample(*a, &b) = [:own, a, b ? b.call(5) : nil]
end

def first_of(x, &b) = x.first(&b)
def last_of(x, &b) = x.last(&b)
def compact_of(x, &b) = x.compact(&b)
def sample_of(x, &b) = x.sample(&b)

def answer
  p yield
rescue NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

[[3, 3], (1..3), { a: 1 }, 7, Own].each do |x|
  answer { first_of(x) }
  answer { first_of(x) { |n| n } }
  answer { last_of(x) }
  answer { last_of(x) { |n| n } }
  answer { compact_of(x) }
end
answer { sample_of([3, 3]) }
answer { sample_of(Own) { |n| n } }

# A value held in a local converts ahead of the call, whoever answers it.
[nil, :to_s, 5].each do |b|
  [[3, 4], Own].each { |x| answer { x.first(&b) } }
end

class TokenList < SimpleDelegator
end

t = TokenList.new([3, nil, 5])
p t.first
p t.last
p t.compact
p t.first(2)
