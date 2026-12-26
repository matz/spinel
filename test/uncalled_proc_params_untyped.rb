# A proc or lambda that nothing calls has no argument to type its parameters
# from. They took the arithmetic Integer default, and the calls in its body
# passed Integers to the methods they call: an inline RBS signature of such a
# method was then contradicted by a call that never runs, and the program
# was refused.
module Markup
  #: (String, String) -> String
  def self.html(code, lang)
    "<pre data-lang=\"#{lang}\">#{code.gsub("<", "&lt;")}</pre>"
  end

  #: (String) -> String
  def self.title(text) = text.capitalize
end

$highlighter = ->(code, lang) { Markup.html(code, lang) }
TITLE = proc { |text| Markup.title(text) }
unused = lambda { |code, lang| Markup.html(code, lang) }

class Page
  def initialize = @render = Proc.new { |code| Markup.html(code, "text") }
  def to_s = Markup.title("page")
end

puts Markup.html("a < b", "ruby")
puts Markup.title("hello")
puts Page.new
