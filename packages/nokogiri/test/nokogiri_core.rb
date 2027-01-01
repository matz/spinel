# nokogiri's core under spinel: parse, search, edit and serialize XML and
# HTML4 (the bundled package's require "nokogiri"), against the real gem
require "nokogiri"

# XML parse and search
xml = Nokogiri::XML(<<~XML)
  <?xml version="1.0" encoding="UTF-8"?>
  <library xmlns:dc="http://purl.org/dc/elements/1.1/">
    <book id="b1" lang="en"><dc:title>Dune</dc:title><price>9.99</price></book>
    <book id="b2" lang="pl"><dc:title>Solaris</dc:title><price>12.50</price></book>
    <!-- a comment -->
    <magazine id="m1"><title>Wired</title></magazine>
  </library>
XML
puts xml.root.name
puts xml.root.children.select(&:element?).map(&:name).join(",")
puts xml.xpath("//book").size
puts xml.xpath("//book/@id").map(&:value).join(",")
puts xml.xpath("//dc:title").map(&:text).join(",")
puts xml.css("book[lang=pl] price").text
puts xml.at_css("#b1")["lang"]
puts xml.at_xpath("//magazine/title").content
puts xml.xpath("sum(//price)").round(2)
puts xml.xpath("count(//book)")
puts xml.root.namespaces.inspect
puts xml.errors.size

# navigation
b1 = xml.at_css("book")
puts b1.next_element["id"]
puts b1.parent.name
puts b1.ancestors.map(&:name).join(",")
puts b1.element_children.map(&:name).join(",")
puts b1.path
puts b1.attributes.keys.sort.join(",")
puts b1.key?("lang"), b1.key?("nope")

# editing
b1["lang"] = "de"
b1.remove_attribute("id")
t = xml.create_element("year")
t.content = "1965 & <later>"
b1.add_child(t)
b1.at_css("price").replace("<cost>10</cost>")
xml.at_css("magazine").remove
b2 = xml.at_css("#b2")
b2.add_next_sibling("<book id='b3'><title>Neuromancer</title></book>")
b2.name = "novel"
puts xml.root.to_xml

# malformed XML: recovered, with errors; strict raises
bad = Nokogiri::XML("<a><b></a>")
puts bad.errors.map { |e| [e.line, e.level].join(":") }.join(" ")
begin
  Nokogiri::XML("<a><b></a>") { |c| c.strict }
  puts "no raise"
rescue Nokogiri::XML::SyntaxError => e
  puts "SyntaxError #{e.line}"
end

# HTML4
html = Nokogiri::HTML(<<~HTML)
  <html><head><title>T</title><meta property="og:image" content="/i.png"></head>
  <body><div class="a b" id="main"><p>One<br>two</p><ul><li>1</li><li>2</li><li>3</li></ul>
  <a href="/x" rel="nofollow">link</a></div></body></html>
HTML
puts html.title
puts html.at_css("meta[property='og:image']")["content"]
puts html.css("li").map(&:text).join("|")
puts html.css("li:nth-child(2)").text
puts html.css("li:last-child").text
puts html.css("div.a.b > p").size
puts html.at_css("#main")["class"]
puts html.at_css("a")["href"]
puts html.css("p").inner_html
html.css("li").each { |li| li["data-n"] = li.text }
html.at_css("ul").add_class("list")
puts html.at_css("ul").to_html
puts html.at_css("body").text.split.join(" ")

# fragments
frag = Nokogiri::HTML.fragment("<b>bold</b> and <i>it</i>")
puts frag.children.size
puts frag.css("b").text
puts frag.to_html
xfrag = Nokogiri::XML.fragment("<x a='1'/><y/>")
puts xfrag.children.map(&:name).join(",")
puts xfrag.to_xml

# NodeSet
set = html.css("li")
puts set.length, set.first.text, set.last.text
puts set.map(&:text).reverse.join(",")
puts (set - Nokogiri::XML::NodeSet.new(html, [set.first])).size
puts set.to_a.class
