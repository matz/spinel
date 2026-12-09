# `to_proc` on a value only the run time knows is a Symbol (an option read out
# of a Hash or an ivar) makes the Symbol's proc, and still the Proc or Method
# the other values make.
class Record
  attr_reader :name

  def initialize(name)
    @name = name
  end

  def nil_ok? = true
  def add(other) = name + other
end

class Validator
  attr_reader :options

  def initialize(options = {})
    @options = options.dup
  end

  def run(record)
    if options[:allow_nil].respond_to?(:to_proc)
      options[:allow_nil].to_proc.call(record)
    else
      options[:allow_nil]
    end
  end

  def bare(record)
    @options[:allow_nil].to_proc.call(record)
  end
end

r = Record.new("ab")
p Validator.new(allow_nil: :nil_ok?).run(r)
p Validator.new(allow_nil: true).run(r)
p Validator.new(allow_nil: ->(x) { x.nil_ok? }).run(r)
p Validator.new({}).run(r)
p Validator.new(allow_nil: :nil_ok?).bare(r)
p Validator.new(allow_nil: :name).bare(r)
p Validator.new(allow_nil: :add).bare(r) rescue p $!.class
v = Validator.new(allow_nil: :name, if: :nil_ok?)
p v.options[:if].to_proc.call(r)
p v.options.fetch(:allow_nil).to_proc.call(r)
p [r, Record.new("c")].map(&v.options[:allow_nil].to_proc)
p v.options[:allow_nil].to_proc.arity
p v.options[:allow_nil].to_proc.lambda?
