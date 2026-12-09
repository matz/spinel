# `klass.new(options.dup, &block)` on a class value the run gives (a
# const_get's), in a program where a class defines an instance method
# `new` (Command) and a class whose value is handed on has a yielding
# initialize with no proc form (a Struct's). The class the receiver could
# be, unable to take the block, once declined the whole constructor
# dispatch, and the instance-`new` split read nil for the object: the
# validator was nil, and the run called validate on it. Now that class's
# arm alone raises, and the validators are built.
module Validators
  class PresenceValidator
    def initialize(options, &block) = (@options = options; @block = block)
    def validate(record) = puts("presence #{@options[:class]} #{record} #{@block ? @block.call : "-"}")
  end
  class LengthValidator
    def initialize(options, &block) = @options = options
    def validate(record) = puts("length #{@options[:class]} #{record}")
  end
  def self.validates_with(*args, &block)
    options = args.last.is_a?(Hash) ? args.pop : {}
    options[:class] = "K"
    args.each do |klass|
      validator = klass.new(options.dup, &block)
      p validator.class
      validator.validate("rec")
      splat = [options.dup]
      again = klass.new(*splat, &block)   # (the splat form takes the keyword emitter's arms)
      again.validate("splat")
    end
  end
  def self.validates(key, opts = {}, &block)
    validator = const_get("#{key.to_s.capitalize}Validator")
    validates_with(validator, opts, &block)
  end
end
class Command
  def new(x) = "cmd #{x}"
end
Point = Struct.new(:x) do
  def initialize(x)
    super
    yield self if block_given?
  end
end
Validators.validates(:presence)
Validators.validates(:length, {min: 1})
Validators.validates(:presence) { "blk" }
puts Command.new.new(1)
pt = Point.new(1) { |o| o.x = 2 }
p pt.x
class Wrapped
  def initialize(x) = (@x = x; yield self)
  def self.new(x, &pr) = "custom #{x} #{pr ? pr.call : "-"}"
end
types = [Point, Array, Wrapped]
p types.first.name
kinds = { point: Point, wrapped: Wrapped }
blk = proc { "pr" }
pick = ->(k) { kinds[k] }
p pick.(:wrapped).new(4, &blk)                # (the class's own self.new takes the block)
