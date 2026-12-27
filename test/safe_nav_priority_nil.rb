# `&.priority` on a boxed receiver whose class reads a nullable Integer
# member must answer nil, as CRuby does, not 0. The same holds for another
# boxed Thread method name and a program class's attr_accessor.
P = Data.define(:priority)
[P.new(priority: nil), P.new(priority: 3), nil].each { |x| p x&.priority }

class Job
  attr_accessor :priority
  def initialize(v) = @priority = v
end
[Job.new(nil), Job.new(3), nil].each { |x| p x&.priority }

class Explicit
  def initialize(v) = @v = v
  def priority = @v
end
[Explicit.new(nil), Explicit.new(3), nil].each { |x| p x&.priority }

M = Data.define(:arity, :count)
[M.new(arity: nil, count: nil), M.new(arity: 2, count: 4), nil].each do |x|
  p [x&.arity, x&.count]
end

class Stop
  attr_reader :stop
  def initialize(v) = @stop = v
end
[Stop.new(nil), Stop.new(true), nil].each { |x| p x&.stop }

[Thread.current, nil].each { |x| p x&.priority }
