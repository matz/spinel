# A splat of a boxed value, whose own call builds a rest array first, runs on the nil path only.
class Policy
  def initialize
    @sources = ["self"]
  end

  def sources(*given)
    return @sources if given.empty?
    return nil if given == [false]
    return given.length if given.length > 3
    @sources = given.map { |s| s.to_s }
    @sources
  end
end

class Request
  def initialize(policy)
    @policy = policy
  end

  def policy
    @policy
  end
end

def extend_sources(request)
  policy = request.policy
  policy.sources(*policy.sources, :unsafe)
  policy.sources
end

p extend_sources(Request.new(Policy.new))
begin
  extend_sources(Request.new(nil))
rescue NoMethodError => e
  puts e.message
end

def spread(request, values)
  policy = request.policy
  policy.sources(*values.sources(:a, :b), :c)
  policy.sources
end

p spread(Request.new(Policy.new), Policy.new)
values = Policy.new
begin
  spread(Request.new(nil), values)
rescue NoMethodError => e
  puts e.message
end
p values.sources
