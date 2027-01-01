# a custom XPath function: the handler's method of the function's name,
# which the extension sends by that name (require "nokogiri/xml/xpath_handlers")
require "nokogiri"
require "nokogiri/xml/xpath_handlers" if RUBY_ENGINE == "spinel"

class Matcher
  def regex(nodes, pattern)
    nodes.select { |n| n.content =~ /#{pattern}/ }
  end

  def shout(text)
    text.to_s.upcase
  end
end

doc = Nokogiri::XML("<r><a>foo</a><a>bar</a><a>baz</a></r>")
puts doc.xpath("//a[nokogiri:regex(., '^ba')]", Matcher.new).map(&:text).join(",")
puts doc.xpath("nokogiri:shout(//a[1])", Matcher.new)
puts doc.css("a:regex('z$')", Matcher.new).map(&:text).join(",")
