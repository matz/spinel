# A send of a computed name on a receiver two classes answer differently, an object and a String: the String's type is
# known first, and the object's methods are still among the names.
class Node
  def write_xml_to(io) = io << "x"
  def write_html_to(io) = io << "h"
end
module Lib
  def self.XML(...) = Doc.parse(...)
end
class Doc < Node
  def self.parse(s, u = nil)
    d = new
    yield d if block_given?
    d
  end
end
class T
  def xml; @xml ||= begin; Lib::XML("a", "b") end; end
  def go
    ["xml", "html"].each { |t| s = +""; xml.send(:"write_#{t}_to", s); p s }
  end
end
class U < T
  def xml; @xml ||= begin; "abc" end; end
  def foo = xml.size
end
T.new.go
p U.new.foo
