class Item
  attr_reader :value

  def initialize(value)
    @value = value
  end
end

class Loader
  def initialize(item_class)
    @item_class = item_class
  end

  def load(values)
    values.map { |value| @item_class.new(value) }
  end
end

class Command
  def self.description
    "a command"
  end
end

class Parser
  def initialize(command_class, command_name: nil)
    @command_class = command_class
  end

  def parse(args)
    args
  end
end

module Program
  PROGRAM_NAME = "prog"

  def self.resolve(args)
    [Command, args.drop(1)]
  end
end

class Runner
  def initialize(registry, parser_class: Parser)
    @registry = registry
    @parser_class = parser_class
  end

  def call(args:)
    command_target, remaining = @registry.resolve(args)
    command_class = command_target.is_a?(Class) ? command_target : command_target.class
    parsed = @parser_class.new(command_class, command_name: "prog").parse(remaining)
    [command_class, parsed, resolve_program_name]
  end

  def has_prog_const?
    @registry.const_defined?(:PROGRAM_NAME)
  rescue NoMethodError
    :no_method
  end

  private

  def resolve_program_name
    if @registry.respond_to?(:const_defined?) && @registry.const_defined?(:PROGRAM_NAME)
      @registry.const_get(:PROGRAM_NAME)
    else
      File.basename($PROGRAM_NAME)
    end
  end
end

loader = Loader.new(Item)
p loader.load([1]).map(&:value)
r = Runner.new(Program)
p r.call(args: ["encode", "x"])
p r.has_prog_const?
p Runner.new(IO).has_prog_const?
p Runner.new(123).has_prog_const?
