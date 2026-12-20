# spinel: gc-stress
# Regexp assignment can collect while finding the match again.
s = +"Qx"
s[/Q+/] += "r"
p s
s[/(x)/, 1] &&= "a" + "b"
p s
p (s[/Q+/] += "!")
p s
