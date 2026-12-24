module X; def uniq = :x; def select = :sel; def sort_by = :sb; end
class Hash; include X; end
p({a: 1}.uniq)
p({a: 1}.sort_by { |k, v| v })
p({a: 1}.select { true })
