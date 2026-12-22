# A target program of make measure: converts a Markdown file to HTML, with
# the kramdown gem. kramdown loads the rouge gem when a machine has it, so
# the script names no syntax highlighter: each machine gives one output.

require "kramdown"

puts Kramdown::Document.new(File.read(ARGV[0]), syntax_highlighter: nil).to_html
