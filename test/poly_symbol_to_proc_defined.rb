# defined? on `to_proc` of a boxed value that may hold a Symbol answers as
# CRuby does, by whether the value has the method.
class Validator
  def initialize(options = {})
    @options = options.dup
  end

  def asked = defined?(@options[:allow_nil].to_proc)
  def in_array = defined?([@options[:allow_nil].to_proc])
  def in_parens = defined?((@options[:allow_nil].to_proc))
  def chain = defined?(@options[:allow_nil].to_proc.call)
  def chain_in_array = defined?([@options[:allow_nil].to_proc.call(1)])
  def call(x) = @options[:allow_nil].to_proc.call(x)
end

p Validator.new(allow_nil: ->(x) { x }).asked
p Validator.new(allow_nil: true).asked
p Validator.new(allow_nil: :itself).asked
p Validator.new(allow_nil: :itself).call(5)
p Validator.new(allow_nil: true).in_array
p Validator.new(allow_nil: true).in_parens
p Validator.new(allow_nil: :itself).in_array
p Validator.new(allow_nil: :itself).in_parens
[true, nil, ->(x) { x }].each do |v|
  p [Validator.new(allow_nil: v).chain, Validator.new(allow_nil: v).chain_in_array]
end
