# CSV::Row#to_h keeps the first field of a header named twice, the one
# row[name] answers.
require "csv"
row = CSV.parse("a,a\n1,2\n", headers: true).first
p row.to_h
p row["a"]
p row.to_hash
row2 = CSV.parse("a,b,a\n1,2,3\n", headers: true).first
p row2.to_h
