$n = 0
def r = ($n += 1; 7)
def fl = ($n += 1; 1.5)
r.equal?(nil);  p $n; $n = 0
r.eql?(nil);    p $n; $n = 0
r.equal?(1.5);  p $n; $n = 0
fl.equal?(nil); p $n
