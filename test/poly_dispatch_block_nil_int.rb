# A user class's reader may return nil, so a dispatch on count or times
# returns an Integer or nil. The Array, Enumerable and Integer arms that
# run a forwarded block wrote a plain Integer into that result.

class Reporter
  attr_accessor :count, :times
end

class Summary < Reporter
end

class Words
  include Enumerable

  def each
    yield "a"
    yield "b"
    yield "a"
  end
end

def count_of(x, &block)
  x.count(&block)
end

def times_of(x, &block)
  x.times(&block)
end

r = Summary.new
p count_of(r)
r.count = 3
p count_of(r)
p count_of(Reporter.new)
p count_of([1, 2, 3]) { |x| x > 1 }
p count_of(1..4) { |x| x.even? }
p count_of(Words.new) { |x| x == "a" }

r.times = 4
p times_of(r)
p times_of(Reporter.new)
n = 0
p times_of(3) { |i| n += i }
p n

class Object
  def try(*args, **kwargs, &block)
    public_send(*args, **kwargs, &block)
  end
end

p r.try(:count)
p [1, 2, 3].try(:count) { |x| x.odd? }
