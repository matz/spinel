# A literal value pattern against a scalar subject of another kind never
# matches; the C compared a double or a long with a char *.
def kind(v)
  case v
  in Integer | Float => n if n > 100 then "big"
  in "" then "empty"
  else "other"
  end
end
puts kind(1.5)
puts kind(200.0)

def sym(v)
  case v
  in "a" then "str"
  in :a then "sym"
  else "other"
  end
end
puts sym(:a)

def str(v)
  case v
  in 1 then "int"
  in 1.5 then "float"
  in :a then "sym"
  in "s" then "str"
  else "other"
  end
end
puts str("s")

def bool(v)
  case v
  in 1 then "int"
  in 1.0 then "float"
  in "" then "str"
  else "other"
  end
end
puts bool(true)

def int(v)
  case v
  in "" then "str"
  in 1.0 then "float"
  else "other"
  end
end
puts int(1)
