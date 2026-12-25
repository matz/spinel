# A blockless Enumerator name on a boxed receiver through `&.`: the value arm
# calls the receiver's own method (a Data member or a class's method) instead
# of turning the object into an Enumerator; a builtin collection there still
# answers its blockless Enumerator, and a nil receiver answers nil.
P = Data.define(:map, :collect, :select, :filter, :find_all, :reject)
def attrs(x)
  [x&.map, x&.collect, x&.select, x&.filter, x&.find_all, x&.reject]
end
[P.new(map: 1, collect: 2, select: 3, filter: 4, find_all: 5, reject: 6), nil].each do |x|
  p attrs(x)
end

P2 = Data.define(:filter, :priority)
def open_ended_cond(prof)
  if prof.nil? then :nil
  elsif prof&.filter then :profile
  else :default
  end
end
[P2.new(filter: nil, priority: nil), P2.new(filter: { "a" => 1 }, priority: 2), nil].each do |x|
  p open_ended_cond(x)
end

Q = Data.define(:filter)
def filter_of(x) = x&.filter
[Q.new(filter: :member), [1, 2], { a: 1 }, nil].each do |x|
  r = filter_of(x)
  p(r.is_a?(Enumerator) ? r.to_a : r)
end

class C
  def initialize(f) = @f = f
  def filter = @f
end
def c_filter(x) = x&.filter
[C.new(7), nil].each do |x|
  p c_filter(x)
end
