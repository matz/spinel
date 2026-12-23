# sub and gsub with a Hash replacement whose keys are not Strings: a match
# is looked up as a String, so a Symbol or Integer key never matches.
p "hello".gsub(/l/, {l: "x"})
p "hello".sub(/l/, {l: "x"})
p "hello".gsub("l", {l: "x"})
p "hello".sub("l", {l: "x"})
p "hello".gsub(/l/, {1 => "x"})
p "hello".gsub(/l/, {l: "x", "l" => "y"})
p "hello".gsub(/l/, Hash.new("d").merge(l: "x"))
p "hello".gsub(*[/l/], **{l: "x"})
p "hello".sub(*[/l/], **{l: "x"})
h = {l: "x"}
p "hello".gsub(/l/, **h)
p "hello".gsub(/l/, h)
s = +"hello"
s.gsub!(/l/, h)
p s
t = +"hello"
t.sub!("l", {1 => "x"})
p t
