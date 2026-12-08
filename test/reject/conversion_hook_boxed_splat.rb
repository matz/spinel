# spinel: reject-subclass: an implicit conversion through to_a of a value whose class only the run time knows, where the program redefines Symbol#to_a, is not supported
# A boxed value's splat did not call a reopening's to_a ([:s] where CRuby
# answers [:h, 2]): refused at the splat.
class Symbol
  def to_a = [:h, 2]
end
v = [:s, "z"][0]
p [*v]
