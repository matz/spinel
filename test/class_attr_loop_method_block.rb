# `%i(...).each(&method(:attr_reader))` in a class body declares a reader for
# each name, as the block `{ |n| attr_reader n }` would, and the constant the
# statement assigns takes the Array, which `each` answers.
class Core
  ATTR_READER_NAMES = %i(
    completion_append_character
    basic_word_break_characters
    completion_proc
  ).each(&method(:attr_reader))

  %i(prompt_proc output_modifier_proc).each(&method(:attr_accessor))

  def initialize
    @completion_append_character = nil
    @basic_word_break_characters = " \t\n"
    @completion_proc = -> (w) { [w] }
  end
end
core = Core.new
core.prompt_proc = -> { "> " }
p Core::ATTR_READER_NAMES, core.basic_word_break_characters, core.completion_proc.call("x"), core.prompt_proc.call
p Core.public_method_defined?(:completion_append_character), Core.public_method_defined?(:completion_proc=)
