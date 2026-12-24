s = "a,b,c"
a = s.split(","); b = a; b[0] << "!"; p a
a = s.split(","); x = a[0]; y = x; y << "!"; p a
def bang(t) = t << "!"
a = s.split(","); bang(a[0]); p a
