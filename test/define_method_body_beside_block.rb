# define_method given a body and a block makes the method of the body: an
# UnboundMethod, a lambda or a proc. The block never runs.
module Esc
  def html_escape(s) = s.gsub("<", "&lt;")
end
class Page
  define_method(:escape_html, Esc.instance_method(:html_escape)) { |b| b }
  define_method(:twice, ->(x) { x * 2 }) { |b| b }
  define_method(:greet, proc { "hi" }) { :block }
end
pg = Page.new
p pg.escape_html("<b>")
p pg.twice(4)
p pg.greet
p Page.instance_method(:twice).arity
