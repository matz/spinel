# A method's match on a boxed Regexp sets the method's own $~, so the
# caller's is left as it was: against nil (no match) and against a String
def against_nil(r) = (r =~ nil)
def against_string(r) = (r =~ "xbx")
def negated(r) = (r !~ nil)
def matched(r) = r.match("xbx")
"abc" =~ /(b)/
p [against_nil([/(b)/, 1][0]), $~ && $1]
p [against_string([/(c)/, 1][0]), $~ && $1]
p [negated([/(b)/, 1][0]), $~ && $1]
p [matched([/(c)/, 1][0]).class, $~ && $1]
