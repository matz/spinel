# `to_proc` on a boxed value that may hold a Symbol calls the value's own
# to_proc and nothing else when it is not a Symbol: a program's own is_a? or
# then is not run.
class Wrap
  def is_a?(k) = raise("is_a? called")
  def to_proc = proc { |x| x * 2 }
end

class Object
  def then = raise("then called")
end

class Validator
  attr_reader :options

  def initialize(options = {})
    @options = options.dup
  end

  def callback = options[:cb].to_proc
end

p Validator.new(cb: Wrap.new).callback.call(3)
p Validator.new(cb: :upcase).callback.call("x")
p Validator.new(cb: ->(x) { x + 1 }).callback.call(1)
