def nm
  yield
rescue NoMatchingPatternError => e
  p e.message
end
s = +"ab"
nm { case s; in String => t if (t << "!"; false) then p 0; end }
p s
