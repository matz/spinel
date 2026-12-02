# The decode methods do not turn nil into "" with to_s: nil and a Symbol
# raise NoMethodError and an Integer raises TypeError, while the encode
# methods still accept any value through to_s.
require "uri"

p URI.decode_www_form_component("a+b")
[nil, 12, :a].each do |v|
  begin
    p URI.decode_www_form_component(v)
  rescue NoMethodError, TypeError => e
    puts "decode_www_form_component(#{v.inspect}): #{e.class}"
  end
  begin
    p URI.decode_uri_component(v)
  rescue NoMethodError, TypeError => e
    puts "decode_uri_component(#{v.inspect}): #{e.class}"
  end
  p URI.encode_www_form_component(v)
  p URI.encode_uri_component(v)
end
