require "rexml/document"

# Child paths: an unprefixed name matches in the default namespace, a prefixed
# one by the namespace URI its prefix is bound to.
r = REXML::Document.new("<r xmlns='u'><b/></r>").root
p r.elements["b"]&.name, r.elements.size
r = REXML::Document.new("<r xmlns:p='u' xmlns:q='u'><p:b/><b/><q:c/></r>").root
p r.elements["b"]&.expanded_name, r.elements["p:b"]&.expanded_name, r.elements["q:b"]&.expanded_name, r.elements["c"]&.expanded_name, r.elements["q:c"]&.expanded_name,r.elements["p:c"]&.expanded_name
p r.elements.to_a("b").map(&:expanded_name), r.elements.to_a("*").map(&:expanded_name)
r2 = REXML::Document.new("<r><a><b>1</b><b>2</b></a><a><b>3</b></a></r>").root
p r2.elements.to_a("a/b").map(&:text), r2.elements.to_a("*/b").map(&:text), r2.elements["a/b"].text
p r2.elements.to_a("a/*").size
d = REXML::Document.new("<r><a/></r>")
p d.elements["r"].name, d.elements["r/a"].name, d.elements["*"].name, d.elements.to_a.size
p d.root.elements["r"]

# A prefix may be used before the same tag declares it, as Inkscape writes its
# files, beside an attribute of that name without a prefix.
late = REXML::Document.new('<svg version="1.1" i:version="1.3" xmlns:i="urn:i"/>').root
puts late.attributes["version"]
puts late.attributes["i:version"]
begin
  REXML::Document.new('<a xmlns:x="u" xmlns:y="u" x:b="1" y:b="2"/>')
rescue REXML::ParseException => e
  puts e.message.lines.first
end
