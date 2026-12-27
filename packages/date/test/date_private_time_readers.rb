# A Date has the time readers as private methods; a DateTime's are public.
require "date"

d = Date.new(2001, 2, 3)
f = d + Rational(45_296, 86_400)
t = DateTime.new(2001, 2, 3, 4, 5, 6)
p %i[hour min minute sec second].map { |m| [d.send(m), f.send(m), t.public_send(m)] }
p [d.respond_to?(:hour), d.respond_to?(:hour, true), t.respond_to?(:hour)]
p [Date.private_method_defined?(:min), DateTime.public_method_defined?(:min)]
begin
  d.hour
rescue NoMethodError => e
  puts e.message
end
[t, d].each do |x|
  p x.sec
rescue NoMethodError => e
  puts e.message
end
