s = "ab cd  ef"
p s.match(/\G\s/, 2)
p s.match(/\G\s/, 3)
p s.match(/\G\s+/, 5)&.[](0)
p s.match?(/\G\s/, 2)
p s.match?(/\G\s/, 3)
p s.match(/\G\w+/, 3)&.[](0)
p s.match(/\G\w+/)&.[](0)
p s.match(/\Gcd|\Gab/, 3)&.[](0)
p s.match(/\Gcd|ef/, 0)&.[](0)
p s.match(/(?:\Gx|ef)/, 0)&.[](0)
p s.match(/(?<=b)\G\s/, 2)&.begin(0)
p s.match(/\A\G\w/, 0)&.[](0)
p s.match(/\A\G\w/, 3)
p s.match(/^\G\w/, 3)
p s.match(/(?=c)\Gc/, 3)&.[](0)
p s.match(/\G(?:a|c)/, 3)&.[](0)
p s.match(/\G\s/, -4)&.begin(0)
p "aaab".scan(/\Ga/)
p "aaab".gsub(/\Ga/, "x")
p "abab".scan(/\G(?:a|b)/)
p "xaa".scan(/\Ga/)
p s.index(/\Gcd/, 3)
p s.index(/\Gcd/, 2)
p s.rindex(/\Gcd/, 3)
p s.rindex(/\Gcd/, 5)
p s.byteindex(/\Gcd/, 3)
p s.byterindex(/\Gcd/, 3)
p s.byterindex(/\Gcd/, 4)
u = "αβ γ"
p u.match(/\G\s/, 2)&.begin(0)
p u.match(/\G\s/, 1)
p u.match(/\Gγ/, 3)&.[](0)
p u =~ /\Gα/
p "zzz" =~ /\Gz+/
p "a1b2" =~ /\G\d/
# a failed match at the position does not go on to every later one
big = ("x" * 99 + " ") * 5_000
hits = 0
i = 0
while i < big.size
  hits += 1 if big.match(/\G\s/, i)
  hits += 1 if big.match?(/\G\s/, i)
  i += 50
end
p hits
p big.match(/\G\s/, 99)&.begin(0)
