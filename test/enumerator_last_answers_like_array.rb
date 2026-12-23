def go(r)
  p r.last(2)
rescue NoMethodError
  p :no_last
end
go([3, 1, 2, 5])
go([3, 1, 2, 5].each)
