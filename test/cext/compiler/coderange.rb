require_relative "coderange"

p CodeRange.ranges
["ascii", "日本語", "\xFF", "\xFF".b].each do |text|
  p CodeRange.cached(text), CodeRange.clean(text)
end
p CodeRange.encoding
