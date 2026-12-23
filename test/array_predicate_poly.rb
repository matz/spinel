def predicates(a)
  p [a.any?, a.all?, a.none?, a.one?]
end

values = [nil, false, 0, "x"]
predicates(values)
values.pop
predicates(values)
values.pop
predicates(values)
values.clear
predicates(values)
values << 0
predicates(values)
values << "x"
predicates(values)
values << false
predicates(values)
