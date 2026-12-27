# spinel: not-cruby
# A prepended module's override of a Regexp method raises where a typed
# Regexp's call would pass it over (a divergence: CRuby runs it).
module Loud
  def to_s = "LOUD"
  def shout = "#{source}!"
end
class Regexp
  prepend Loud
end

p(/ab/.shout)
begin
  p(/ab/.to_s)
rescue NotImplementedError => e
  puts e.message
end
