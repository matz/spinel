def t3(s)
  case s
  when /(\w)(\w)/ then [1, 2].map { |i| "q" =~ /(q)/; $1 } + [$1]
  end
end
p t3("mn")
