require "rexml/document"

a = REXML::Element.new("r").attributes
p a.length, a.size
a["id"] = "1"
p a.length, a.size
a["id"] = "2"
p a.length, a.size
a["xmlns:p"] = "urn:p"
a["xmlns:q"] = "urn:q"
a["p:id"] = "3"
a["q:id"] = "4"
p a.length, a.size, a.to_a.length
a["q:id"] = nil
p a.length, a.size, a.to_a.length
