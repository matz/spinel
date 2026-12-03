# #next run past the end of a value walk's Enumerator (map, select,
# group_by, ...), or of its with_index: StopIteration#result is the walk
# with each block value nil, as CRuby's each answers it then.
def result_of(en)
  en.next while true
rescue StopIteration => e
  e.result
end

p result_of([1, 2].map)
p result_of((1..3).map)
p result_of((1..3).map.with_index(1))
p result_of([1, 2].map.with_index)
p result_of([1, 2].select)
p result_of([1, 2].each.with_index)
p result_of([3, 4].each_with_index)
p result_of([1, 2].map.each_with_index)
p result_of([1, 2].reject.with_index)
p result_of([1, 2].sort_by)
p result_of([1, 2].flat_map)
%i[map collect flat_map collect_concat select filter find_all filter_map reject partition group_by
   find detect find_index min_by max_by sort_by minmax_by].each do |m|
  p [m, result_of([3, 1, 2].send(m)), result_of([3, 1, 2].send(m).with_index(1)), result_of([].send(m))]
end
