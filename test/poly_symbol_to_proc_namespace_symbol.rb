# `to_proc` on a boxed Symbol inside a namespace that defines its own Symbol
# makes the core Symbol's proc.
module App
  class Symbol; end

  class Validator
    def initialize(options = {})
      @options = options.dup
    end

    def callback = @options[:cb].to_proc
  end
end

p App::Validator.new(cb: :upcase).callback.call("x")
p App::Validator.new(cb: ->(x) { x * 2 }).callback.call(2)
