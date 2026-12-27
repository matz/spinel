# `for x, y in a` binds x the nil of an Array gap, and builds over an Array of Strings
ga = [1]; ga[2] = 3
for x, y in ga; p x, y; end
for w, in ga; p w; end
fa = [1.5]; fa[2] = 2.5
for g, h in fa; p g, g.nil?; end
sa = ["a"]; sa[2] = "c"
for s, t in sa; p s, t; end
def walk(l)
  for u, v in l
    p u
  end
end
walk(ga)
