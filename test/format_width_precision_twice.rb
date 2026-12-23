# String#% and format take one width and one precision per conversion, as
# CRuby's sprintf checks: a second width is "width given twice", a second
# `.` is "precision given twice", and a width after the precision is
# "width after precision". The spec collector here appended each to the
# conversion's spec, so "%5*s" padded and "%.5.5s" cut as if one were
# given. A `0` ahead of the width is still the zero flag, and a `*` right
# after the `.` the precision's own star.
def t; yield; rescue ArgumentError => e; "ArgumentError: #{e.message}"; end
p t { "%**s" % [5, 5, 5] }, t { "%5*s" % [5, 5] }, t { "%*5s" % [5, 5] }, t { "%5 5s" % 5 }
p t { "%.5.5s" % 5 }, t { "%.5.*s" % [5, 5] }, t { "%.*.5s" % [5, 5] }
p t { "%.5*s" % [5, 5] }, t { "%.55s" % 5 }, t { "%.*5s" % [1, 5] }
p t { "%05d" % 42 }, t { "%0*d" % [5, 42] }, t { "%-5s|" % "ab" }, t { "%*s" % [5, "ab"] }, t { "%-*s|" % [5, "ab"] }
p t { "%10.3f" % 3.14159 }, t { "%.*f" % [2, 3.14159] }, t { "%*.*f" % [8, 2, 3.14159] }, t { "%1$*2$s|" % ["a", 4] }
p t { format("%5.2s|%-5.2s|", "abc", "abc") }, t { format("%010.3f", 3.14159) }, t { format("%+.2e", 12345.678) }
# A second width is named ahead of the precision between, and digits after
# a `<name>` are a width of their own, not more of the ones before it.
p t { "%5.2*s" % [2, "abc"] }, t { "%5.*5s" % [2, "abc"] }
h = { n: "abc" }
p t { "%5<n>5s" % h }, t { "%.2<n>3s" % h }, t { "%5<n>.2s" % h }, t { "%<n>5s" % h }, t { "%.2<n>s" % h }
# Digits after the `.` are the precision, never an argument's number.
two = ["abc", "defghi"]
p t { "%.2$5s" % two }, t { "%5.2$s" % two }, t { "%5.2$3s" % two }, t { "%1$.2$s" % two }, t { "%5.1$2s" % two }
p t { "%*1$.*2$3$d" % [8, 3, 42] }, t { "%2$.2s" % two }
p t { "%.<n>*s" % { n: 3 } }, t { "%.*s" % [-1, "abc"] }, t { "%.*f" % [-1, 2.5] }
