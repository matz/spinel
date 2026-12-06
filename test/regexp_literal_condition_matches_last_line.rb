$_ = "575"
p 1 if /575/
p 2 unless /575/
p(/575/ ? "yes" : "no")
p(/x+/ ? "yes" : "no")
p(/5./ ? $~[0] : nil)
pat = "7"
p(/#{pat}/ ? "i" : "n")
p 3 if /5/ && /7/
nums = 0
["abc", "bcd", "cab", "xyz"].each do |l|
  $_ = l
  nums += 1 if /a/
  puts "b: #{$_}" if /^b/
end
p nums
