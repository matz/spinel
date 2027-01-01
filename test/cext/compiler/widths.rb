require_relative "widths"
["text", 42, :word, nil, "éé"].each do |v|
  p CextWidths.render(v).bytes
  p CextWidths.stars(v).bytes
end
p CextWidths.wide("abc") == " " * 300 + "a"
