class Missing
  undef_method :==
end
begin
  case [1]
  when Missing.new then p :unexpected
  else p :miss
  end
rescue NoMethodError => e
  p e.name
end
begin
  p(case {a: 1}
    when Missing.new then :unexpected
    else :miss
    end)
rescue NoMethodError => e
  p e.name
end
