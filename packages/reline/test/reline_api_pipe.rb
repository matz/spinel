# The documented API around readline, as a shell built on Reline uses it:
# the delegated accessors and their defaults, the hooks, the history, the
# editing mode, Face configuration and a module prepended into LineEditor,
# whose override of rerender runs (once reported) as Reline renders.
ENV["TERM"] = "dumb"
ENV["INPUTRC"] = File::NULL   # the user's inputrc must not set the history size or the editing mode
require "reline"
Reline.output = File.open(File::NULL, "w")

module PromptPrefixRedraw
  def rerender
    $stdout.puts "patched rerender" unless @patched_rerender_seen
    @patched_rerender_seen = true
    super
  end
end
Reline::LineEditor.prepend(PromptPrefixRedraw)

Reline::Face.config(:completion_dialog) do |conf|
  conf.define :default, foreground: :white, background: :blue
  conf.define :enhanced, foreground: :white, background: :magenta
  conf.define :scrollbar, foreground: :white, background: :blue
end

p Reline.completion_append_character, Reline.basic_word_break_characters.length
Reline.completion_case_fold = true
Reline.completer_word_break_characters = " \t\n;|&"
Reline.autocompletion = false
Reline.emacs_editing_mode
p Reline.vi_editing_mode?, Reline.completer_word_break_characters, Reline.completion_case_fold
Reline.completion_proc = ->(word) { %w[alpha beta].grep(/\A#{Regexp.escape(word)}/) }
p Reline.completion_proc.call("al")
Reline.pre_input_hook = -> {
  Reline.insert_text("x")
  $stdout.puts "line_buffer=#{Reline.line_buffer.inspect} point=#{Reline.point}"
  Reline.pre_input_hook = nil
}
Reline::HISTORY << "one" << "two"
p Reline::HISTORY.size, Reline::HISTORY.to_a, Reline::HISTORY.empty?
Reline::HISTORY.delete_at(0)
p Reline::HISTORY.length, Reline::HISTORY.to_a.last
line = Reline.readline("> ", true)
p line, Reline::HISTORY.size
Reline::HISTORY.clear
p Reline::HISTORY.size, Reline::Core.instance_method(:readline).arity
p Reline.readline("> ", false)
