# frozen_string_literal: true
require_relative 'prompt'
module Shell
  class REPL
    include Prompt
    def initialize = @n = 1
    def show = puts(prompt)
  end
  # a path only the run knows: it may name any file, but runs no earlier
  # than this file's load
  def self.load_library(name)
    require name
  end
  def self.set_prompt(&block)
    REPL.prompt_proc = block
    nil
  end
end
