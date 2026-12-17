# Regexp.linear_time? of a Regexp or a String held in a slot of more than
# one type looks at the pattern it holds.
r = /(a)\1/
r = 1 if ARGV.size > 99
p Regexp.linear_time?(r)
a = '(a)\1'
a = 1 if ARGV.size > 99
p Regexp.linear_time?(a)
def lt(r) = Regexp.linear_time?(r)
p lt(/(a)\1/)
p lt(/a+/)
p lt("a+b")
if ARGV.size > 99 then lt("s") end
[/a+/, /(?<=a)b/, /(?>a)/, "(b)\\1", 1, nil].each do |v|
  begin
    p Regexp.linear_time?(v)
  rescue TypeError => e
    p e.message
  end
end
