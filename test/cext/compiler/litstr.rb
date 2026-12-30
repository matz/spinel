require_relative "litstr"
p LitStr::SIZE, LitStr::EMPTY
LitStr.strings.each do |s|
  p s.bytes, s.encoding.name, s.frozen?
end
