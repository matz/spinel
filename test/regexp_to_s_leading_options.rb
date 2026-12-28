# Regexp#to_s reads an option group that leads the source into the flags it
# writes: /(?i)a/ and /a/i print alike. inspect and source stay as written.
p(/(?i)a/.to_s, /(?i:a)/.to_s, /a/i.to_s)
p(/(?i)a/.inspect, /(?i)a/.source, /(?i)a/.options)

# toggles fold in turn, then one scoped group; the letters add to the
# Regexp's own flags or take from them
p(/(?i)(?m)a/.to_s, /(?i)(?m:a)/.to_s, /(?i:(?m:a))/.to_s, /(?mix)a/.to_s)
p(/(?-i)a/i.to_s, /(?m-i:a)/ix.to_s, /(?:a)/m.to_s, /(?i)/.to_s, /(?i:)/.to_s)
p(/(?i)a|b/.to_s, /(?i:a|b)/.to_s, /(?i:(a)(b))/.to_s, /(?i)a\/b/.to_s, %r{(?i:a/b)}.to_s)

# a scoped group folds only when it holds all of the source
p(/(?i:a)b/.to_s, /(?i:a)(b)/.to_s, /(?i:a)|(?m:b)/.to_s, /(?i:a)*/.to_s, /(?i:a)\)/.to_s)
p(/a(?i)b/.to_s, /(?i:a)(?#c)/.to_s)

# a parenthesis that opens or closes nothing: escaped, in a class, in a
# comment, after \c, in a name
p(/(?i:a\))/.to_s, /(?i:[)])/.to_s, /(?i:[[:alpha:])]\))/.to_s, /(?i:a(?#:\)))/.to_s)
p(Regexp.new("(?x:a # )\n)").to_s, Regexp.new("(?i:a # )\n)", Regexp::EXTENDED).to_s)
p(Regexp.new("(?x)(?i:a) # )").to_s, Regexp.new("(?-x:a#)(b)", Regexp::EXTENDED).to_s)
p(Regexp.new("(?i:\\c))").to_s, Regexp.new("(?i:\\c()b\\c)").to_s, Regexp.new("(?i:\\C-(a)").to_s, Regexp.new("(?i:[\\c])])").to_s)
p(Regexp.new("(?i:(?<n(>x))").to_s, Regexp.new("(?i:(?<n(>x))(?<m>c)").to_s, Regexp.new("(?i:(?'n('x))").to_s)
p(Regexp.new("(?i:(?<n(>a)\\k<n(>)").to_s, Regexp.new("(?i:(?<n(>a)?(?(<n(>)b|c))").to_s, Regexp.new("(?i:(?<=a)b)").to_s)

# another "(?" group after a toggle puts the toggle back
p(/(?i)(?=a)/.to_s, /(?i)(?<n>a)/.to_s, /(?=a)/.to_s, /(?>a)/i.to_s)

# where the form is used: interpolation, Regexp.union, a boxed Regexp
r = /(?i)a/
p(/#{r}b/, "#{r}", Regexp.union(r, /b/), Regexp.union(["x", r]))
[r, 1].each { |x| puts x.to_s }
p(/\A#{r}b\z/.match?("Ab"), /\A#{r}b\z/.match?("AB"))
