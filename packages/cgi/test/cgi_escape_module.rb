# CGI::Escape is a module that holds the escapes as instance methods, for a
# program that includes it and calls them bare.
require "cgi"
module Helper
  include CGI::Escape
  def link(url, text) = %(<a href="#{escapeHTML(url)}?q=#{escape(text)}">#{h(text)}</a>)
end
class Page
  include Helper
  def back(s) = unescapeHTML(unescape(s))
  def tag(s) = escapeElement(s, "B", "I")
end
page = Page.new
puts page.link("/a&b", "x <y>")
p page.back("a+%26lt%3Bb")
p page.tag("<b>x</b><p>")
p page.escapeURIComponent("a b"), page.unescape_uri_component("a%20b+c")
p CGI::Escape.class, Page.include?(CGI::Escape)
include CGI::Escape
p escape("a b"), escape_html("<")
