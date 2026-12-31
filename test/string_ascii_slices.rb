[(+"abc").force_encoding("US-ASCII"), "abc".b, "abc"].each do |s|
  p [s.byteslice(0), s.byteslice(1, 2), s.byteslice(1..), s.byteslice(3, 0)].map { |part| part.encoding.name }
  p [s[1], s[0, 1], s.slice(1..2), s[3, 0], s * 2, s * 0].map { |part| part.encoding.name }
  p s.byteslice(4, 1)
end
