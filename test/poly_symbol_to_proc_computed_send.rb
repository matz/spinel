# A send of `to_proc` by a name computed at run time, on a boxed value in a
# program where a Symbol can be a Hash value, returns the Proc's or the
# Method's own to_proc.
class Validator
  attr_reader :options

  def initialize(options = {})
    @options = options.dup
  end
end

def twice(x) = x * 2

name = [:to_proc, :to_s][ARGV.size]
p Validator.new(cb: ->(x) { x + 1 }).options[:cb].send(name).call(1)
p Validator.new(cb: method(:twice)).options[:cb].send(name).call(4)
p Validator.new(cb: :upcase).options[:cb].to_proc.call("x")
