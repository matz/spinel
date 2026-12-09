# A Regexp matched against nil clears $~ (=~, !~, match), as a miss does;
# nil =~ re (NilClass#=~), match? and === leave it
s = [nil, "x"][0]
"abc" =~ /(b)/
p(nil =~ /(b)/, $~ && $1)
"abc" =~ /(b)/
p(s =~ /(b)/, $~ && $1)
"abc" =~ /(b)/
p(/(b)/ !~ s, $~ && $1)
"abc" =~ /(b)/
p(/(b)/.match(s, 1), $~ && $1)
"abc" =~ /(b)/
p(/(b)/.match(s) { |m| :blk }, $~ && $1)
"abc" =~ /(b)/
$_ = nil
p(~/(b)/, $~ && $1)
"abc" =~ /(b)/
p(/(b)/ === s, $~ && $1)
"abc" =~ /(b)/
p(/(b)/ =~ s, $~ && $1)
"abc" =~ /(b)/
p(/(b)/.match(s), $~ && $1)
"abc" =~ /(b)/
p(/(b)/.match?(s), $~ && $1)
t = nil
"abc" =~ /(b)/
p(/(b)/ =~ t, $~)
# a boxed Regexp against nil, and a literal nil subject
r = [/(b)/, 1][0]
"abc" =~ /(b)/
p(r =~ s, $~ && $1)
"abc" =~ /(b)/
p(r !~ s, $~ && $1)
"abc" =~ /(b)/
p(r =~ nil, $~ && $1)
"abc" =~ /(b)/
p(/(b)/ =~ nil, $~ && $1)
"abc" =~ /(b)/
p(/(b)/ !~ nil, $~ && $1)
