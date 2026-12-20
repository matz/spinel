# `map(&rev)` with a Symbol the run makes, in a local a later write boxes:
# the send by the Symbol's name reaches the element's builtin method.
rev = "esrever".reverse.to_sym
p ["ab"].map(&rev)
rev = { k: rev }.fetch(:k)

up = "ESACPU".downcase.reverse.to_sym
p ["x", "yz"].select(&:frozen?).size
p ["x", "yz"].map(&up)
up = [up].first
p [1, 2, 3].sum(&("f" + "loat").then { |s| ("to_" + s[0]).to_sym })

bad = "zz_nope".to_sym
begin
  p ["a"].map(&bad)
rescue NoMethodError => e
  puts e.message
end
bad = { k: bad }.fetch(:k)
