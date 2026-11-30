# spinel: not-cruby -- decimal_class other than Float is not supported yet and raises by name.
require "json"

begin
  JSON.parse('[1.5]', decimal_class: Object)
rescue ArgumentError => error
  puts error.message
end
p JSON.parse('[1.5]', decimal_class: Float)
p JSON.parse('[1.5]', decimal_class: nil)
