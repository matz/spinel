class Command
  def self.description
    "a command"
  end

  def self.options
    []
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
    name = args.first
    [name == "other" ? Command.new : Command, args.drop(1)]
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

  private

  def resolve_program_name
    if @registry.respond_to?(:const_defined?) && @registry.const_defined?(:PROGRAM_NAME)
      @registry.const_get(:PROGRAM_NAME)
    else
      File.basename($PROGRAM_NAME)
    end
  end
end

runner = Runner.new(Program)
p runner.call(args: ["encode", "x"])
p runner.call(args: ["other"])
