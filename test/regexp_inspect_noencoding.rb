# Regexp#inspect shows the n option; to_s and == do not see it
p(/a/n, /a/in, /a/mnix, /a/u, /a/)
p(/a/n.to_s, /a/n.source, /a/n.options, /a/n == /a/)
p Regexp.new("a", Regexp::NOENCODING), Regexp.new(/a/n), Regexp.union(/a/n), Regexp.union(/a/n, /b/)
x = [/a/n, 1][0]
p x, [/a/n], "#{x}"
s = "b"
p(/#{s}/n, /#{s}c/in)
p(/\xff/n.options)
puts(/\xff/n.inspect)
