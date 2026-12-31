rows = [{name: "né", n: 1}, {name: "abc", n: 2}]
p rows.sum { |row| row[:name].size + row[:n] }
p rows.map { |row| row[:missing] }

row = {name: "test", n: 4}
mixed = [row, {"name" => 1}, {name: nil, "name" => 2}]
mixed.each { |item| p item[:name], item[:missing] }
row.delete(:name)
p mixed.first[:name]
row[:name] = "again"
p mixed.first[:name]
