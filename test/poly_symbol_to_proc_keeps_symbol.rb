# Each `to_proc` on a boxed value that holds a Symbol makes a proc that keeps
# the Symbol of its own conversion: a later conversion, in the next run of a
# block or of a loop, does not change the procs made before it.
class Validator
  attr_reader :options

  def initialize(options = {})
    @options = options.dup
  end
end

vs = [Validator.new(cb: :upcase), Validator.new(cb: :downcase), Validator.new(cb: ->(x) { x * 2 })]
cbs = vs.map { |v| v.options[:cb].to_proc }
p cbs.map { |c| c.call("aB") }

cbs = []
i = 0
while i < vs.size
  cbs << vs[i].options[:cb].to_proc
  i += 1
end
p cbs.map { |c| c.call("aB") }
p cbs.map(&:arity)
p cbs.map(&:lambda?)
