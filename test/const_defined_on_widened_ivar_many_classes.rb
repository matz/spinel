require "json"

class C00; end; class C01; end; class C02; end; class C03; end; class C04; end
class C05; end; class C06; end; class C07; end; class C08; end; class C09; end
class C10; end; class C11; end; class C12; end; class C13; end; class C14; end
class C15; end; class C16; end; class C17; end; class C18; end; class C19; end
class C20; end; class C21; end; class C22; end; class C23; end; class C24; end
class C25; end; class C26; end; class C27; end; class C28; end; class C29; end
class C30; end; class C31; end; class C32; end; class C33; end; class C34; end
class C35; end; class C36; end; class C37; end; class C38; end; class C39; end
class C40; end; class C41; end; class C42; end; class C43; end; class C44; end
class C45; end; class C46; end; class C47; end; class C48; end; class C49; end
class C50; end; class C51; end; class C52; end; class C53; end; class C54; end
class C55; end; class C56; end; class C57; end; class C58; end; class C59; end
class C60; end; class C61; end; class C62; end; class C63; end; class C64; end

ALL_CLASSES = [
  C00, C01, C02, C03, C04, C05, C06, C07, C08, C09,
  C10, C11, C12, C13, C14, C15, C16, C17, C18, C19,
  C20, C21, C22, C23, C24, C25, C26, C27, C28, C29,
  C30, C31, C32, C33, C34, C35, C36, C37, C38, C39,
  C40, C41, C42, C43, C44, C45, C46, C47, C48, C49,
  C50, C51, C52, C53, C54, C55, C56, C57, C58, C59,
  C60, C61, C62, C63, C64
]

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

p ALL_CLASSES.size
runner = Runner.new(Program)
p runner.call(args: ["encode", "x"])
p runner.call(args: ["other"])
