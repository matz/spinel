def t9(s)
  case s
  when /(a)/
    yield
    $1
  end
end
p t9("a") { "b" =~ /(b)/ }
