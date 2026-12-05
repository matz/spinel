# frozen_string_literal: true
module Shell
  module Prompt
    def self.included(base)
      base.class_eval do
        class << self
          attr_accessor :prompt_proc
        end
      end
    end
    def prompt
      if self.class.prompt_proc
        instance_exec(&self.class.prompt_proc)
      else
        "> "
      end
    end
  end
end
