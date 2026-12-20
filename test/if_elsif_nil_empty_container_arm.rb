# A conditional whose arms answer an Integer, nil and an empty `{}` or
# `[]` (the last two in an `elsif`) answers each of them.
def ni(x, c)
  if x > 0
    x
  elsif c
    nil
  else
    {}
  end
end
def na(x, c)
  if x > 0
    x
  elsif c
    nil
  else
    []
  end
end
def ns(s, c)
  unless s.empty?
    s
  else
    c ? [] : nil
  end
end
k = ni(-1, true)
p k, ni(-1, false), ni(3, true)
p na(-1, true), na(-1, false), na(4, false)
p ns("a", true), ns("", true), ns("", false)
