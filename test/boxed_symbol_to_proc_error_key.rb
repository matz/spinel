# `f.to_proc` of a boxed value sends by a Symbol the program spells. `receiver:` of the NoMethodError a call may raise
# is written by the compiler and is none of them: a method of that name keeps the type its callers give.
class Gauge
  def initialize(v) = @v = v
  def receiver(k) = @v - k
  def twice = @v * 2
end

# a method the run may leave undefined: a call of it may raise
if ARGV.empty?
  class Gauge
    def late(k = 1) = @v + k
  end
end

def conv(opts)
  f = opts[:f]
  f ? f.to_proc : nil
end

opts = { g: 1 }
%w[a b].each { |k| opts[k.to_sym] = k }

g = Gauge.new(4)
p conv({ f: :twice }).call(g)
p conv({ f: ->(x) { x } }).call(3)
p g.receiver(1), g.late
begin
  conv({ f: :nope }).call(g)
rescue NoMethodError => e
  puts e.message, e.receiver.equal?(g)
end
