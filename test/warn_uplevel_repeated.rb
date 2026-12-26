# of a repeated uplevel: the last counts, the level printed as the one checked
$stderr = $stdout
def a
  warn("x", uplevel: 1, uplevel: 2)
  warn("y", uplevel: 2, uplevel: 1)
  warn("z", uplevel: 1, **{}, uplevel: 2)
  warn("w", uplevel: 2, uplevel: 0)
end
def b
  a
end
b
def c(**o)
  warn("v", uplevel: 1, **o, uplevel: 2)
  warn("u", uplevel: 2, **o, uplevel: 0)
end
def d
  c
end
d
