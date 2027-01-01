[(+"abc").force_encoding("US-ASCII"), "abc".b, +"abc"].each do |s|
  h = {s => 42}
  match = /b/.match(s)
  s.replace("xyz")
  p [h.keys[0].encoding.name, match.string.encoding.name, h.keys[0], match.string, h["abc"]]
end
