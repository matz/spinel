# A `when` with a String Range covers a String, never another Range.
def ends(a, b)
  puts "ends #{a}"
  a..b
end
x = ARGV.fetch(0, "b")
case "a"..x
when "a".."c" then p :wide
when "a".."b" then p :same
when ends("a", "z") then p :called
else p :none
end
r = case ("a"..x) when ("a"..x) then 1 when Range then 2 else 3 end
p r
case "b"
when "x".."z" then p :no
when "a"..x then p :string
end
