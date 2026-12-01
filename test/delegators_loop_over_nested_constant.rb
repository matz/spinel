# A module body's loop over a nested class's table of names defines the
# forwarding methods a `def_single_delegators` line per name would: the
# accessor is a literal, each name an interpolated Symbol of the loop's
# variable, with or without a suffix. The table stays a constant of its class.
require "forwardable"
module Line
  class Core
    ATTR_READER_NAMES = %i(
      completion_proc
      prompt
    )
    attr_accessor :completion_proc, :prompt
    def initialize = (@prompt = "> "; @completion_proc = nil)
    def readline(text) = "#{@prompt}#{text}"
  end
  extend SingleForwardable
  def self.core = @core ||= Core.new

  (Core::ATTR_READER_NAMES).each { |name|
    def_single_delegators :core, :"#{name}", :"#{name}="
  }
  def_single_delegators :core, :readline
end
Line.prompt = "$ "
Line.completion_proc = ->(w) { [w.upcase] }
p Line.prompt, Line.completion_proc.call("a"), Line.readline("ls"), Line::Core::ATTR_READER_NAMES
p Line.respond_to?(:prompt=), Line.respond_to?(:completion_proc), Line.respond_to?(:nothing)
