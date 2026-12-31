[(+"AéB").force_encoding("US-ASCII"), (+"A\xFFB").force_encoding("US-ASCII"), "AéB".b, "AéB"].each do |s|
  p s.codepoints
  s.each_codepoint { |c| p c }
  p s.each_codepoint.to_a
end

s = +"é"
points = s.each_codepoint
p points.to_a
s.force_encoding("US-ASCII")
p points.to_a
s.force_encoding("UTF-8")
p points.to_a
