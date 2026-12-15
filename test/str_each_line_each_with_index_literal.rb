# each_line.each_with_index { } on a String no variable
# names (a literal, a call's answer) answer the String, as with a variable
p("a\nb".each_line.each_with_index { |l, i| })

def text
  "x\ny\n"
end

seen = []
r = text.each_line.each_with_index { |l, i| seen << [l, i] }
p r
p seen
p("q\nr".each_line.each_with_index { |l, i| break i if l == "r" })
