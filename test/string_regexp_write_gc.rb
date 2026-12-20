# spinel: gc-stress
s = +"abc"
s[/b/] += "!"
p s
s[/(b)(!)/, 2] *= 3
p s
p (s[/!+/] += "?")
p s
