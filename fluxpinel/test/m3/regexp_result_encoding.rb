["abc".b, "abc"].each do |text|
  /(b)/.match(text)
  p [$1, $&, $`, $'].map { |part| part.encoding.name }
  p text.rpartition(/b/).map { |part| part.encoding.name }
  p text.partition(/z/).map { |part| part.encoding.name }
  p text.gsub(/b/) { "x".b }.encoding.name
end
