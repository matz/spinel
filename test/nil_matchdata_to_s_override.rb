class NilClass
  def to_s = "empty override"
end
p nil.to_s
p [$~.to_s, $~&.to_s, $&]
/x/ =~ "x"
p [$~.to_s, $~&.to_s, $&]
/x/ =~ "z"
p [$~.to_s, $~&.to_s, $&]
