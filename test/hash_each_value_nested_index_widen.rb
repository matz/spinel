# Hash#each_value yields values, so indexing a yielded container at 1 widens
# the inner Hash.
h1 = { a: { 1 => { b: 1 } } }
h1.each_value { |row| row[1]["x"] = 2 }
p [:hash_of_hash, h1]

h2 = { a: [0, { b: 1 }] }
h2.each_value { |row| row[1]["x"] = 2 }
p [:hash_of_arr, h2]

h3 = { a: [0, { b: 1 }] }
h3.each_value do |row|
  _, inner = row
  inner["x"] = 2
end
p [:masgn_each_value, h3]

h4 = { a: { b: 1 } }
h4.each_value { |inner| inner["x"] = 2 }
p [:direct_each_value, h4]

h5 = { a: { b: 1 } }
h5.each { |pair| pair[1]["x"] = 2 }
p [:each_pair_idx, h5]

h6 = { a: { b: 1 } }
h6.each_with_object([]) { |pair, acc| pair[1]["x"] = 2; acc << pair[0] }
p [:ewo_pair_idx, h6]

h7 = { a: { b: 1 } }
h7.each_with_index do |pair, idx|
  _, v = pair
  v["x"] = idx
end
p [:ewi_pair_masgn, h7]
