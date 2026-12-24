h = {"a"=>1, "b"=>2, "c"=>3, "d"=>4}
p h.map { |k, v| h.delete(k); k }
h = {"a"=>1, "b"=>2, "c"=>3, "d"=>4}
p h.sum { |k, v| h.delete(k); v }
h = {"a"=>1, "b"=>2, "c"=>3, "d"=>4}
p h.select { |k, v| h.delete(k); true }
h = {"a"=>1, "b"=>2, "c"=>3, "d"=>4}
p h.sort_by { |k, v| h.delete(k); v }
