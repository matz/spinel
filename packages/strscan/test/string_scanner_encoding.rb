require "strscan"

[(+"abc").force_encoding("US-ASCII"), "abc".b, "abc"].each do |text|
  scanner = StringScanner.new(text)
  p [scanner.peek(2), scanner.scan(/(a)/), scanner[1], scanner.matched,
     scanner.pre_match, scanner.post_match, scanner.rest].map { |s| s.encoding.name }
  scanner.terminate
  p scanner.rest.encoding.name
end
