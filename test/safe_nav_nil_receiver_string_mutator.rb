# A mutator called with `&.` on a receiver that is nil built no C
def pn = (puts "pn"; "a")
s = nil
p s&.slice!(/#{pn}/), s&.slice!("a"), s&.gsub!("a", "b"), s&.upcase!
s&.concat("x")
p s&.slice!(0, 1), s
