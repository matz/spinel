require "csv"

p CSV.parse("", headers: true).to_a
p CSV.parse("h1,h2\n", headers: true).to_a
p CSV.parse("\n\nh1,h2\na,b\n", headers: true, skip_blanks: true).to_a
p CSV.parse("\n\nh1,h2\na,b\n", headers: true).to_a
p CSV.parse("a,b\n1,2\n", headers: "").to_a
p CSV.parse("a,b\n1,2\n", headers: :first_row).to_a

t = CSV.parse("h1,h2,h1\na,b,c\nx,y,z\n", headers: true)
p t["h1"]
p t[0]["h1"]
p t["missing"]
p t[0].header?("h2")
p t[0].include?("nope")

t = CSV.parse("a,b\n1,2\n", headers: [:x, :y])
p t[0][:x]
p t[:y]

t = CSV.parse("h1,h2\na,b\nx,y\n", headers: true)
t[0]["h3"] = "new"
p t[0]["h3"]
p t[0].headers
p t[1]["h3"]
p t["h3"]
p [t[1].headers, t[1].header?("h3"), t[1].to_h]
t[1]["h3"] = "other"
p t["h3"]

key = +"extra"
t[0][key] = "value"
key.replace("changed")
p [t[0].headers, t[0]["changed"], t[0]["extra"]]
t[0]["other"] = "later"
key.replace("other")
p [t[0]["other"], t["other"]]

c = CSV.new("h1,h2\na,b\nx,y\n", headers: true)
r0 = c.shift
c.headers[0] = "renamed"
r1 = c.shift
p [c.headers, r0.headers, r0["renamed"], r0["h1"], r1.headers, r1["renamed"], r1["h1"]]
c = CSV.new("h1,h2\na,b\nx,y\n", headers: true)
c.shift["h3"] = "new"
p [c.headers, c.shift.headers]
hdrs = [+"a", +"b"]
c = CSV.new("1,2\n3,4\n", headers: hdrs)
p [hdrs.equal?(c.headers), hdrs[0].frozen?]
r0 = c.shift
hdrs[0] = "z"
p [r0.to_h, c.shift.to_h]

CSV.parse("n,v\na,1\nb,2\n", headers: true, converters: :integer) { |row| p row.to_h }

r = CSV::Row.new(["a", "b"], ["1", "2"], false)
p r["a"]
p CSV::Row.new(["a"], ["1"], true).header_row?
p CSV::Row.new(["a"], ["1"]).header_row?

hdrs = ["a", "b"]
r = CSV::Row.new(hdrs, ["1", "2"])
hdrs[0] = "z"
p [r["z"], r["a"], r.headers]
hdrs = ["a", "b"]
t = CSV.parse("1,2\n3,4\n", headers: hdrs)
hdrs[0] = "z"
p [t[0]["z"], t[0]["a"]]
t = CSV.parse("h1,h2\na,b\nx,y\n", headers: true)
t.headers[0] = "renamed"
p [t[0]["renamed"], t[0]["h1"], t[0].header?("renamed"), t[0].to_h]
t.headers.pop
t.headers.push("h3")
p [t[0]["h3"], t[0]["h2"]]
t[0]["h_new"] = "added"
p t["h_new"]
p t.headers

class LikeH1
  def to_str
    "h1"
  end

  def ==(other)
    other == "h1"
  end
end
t = CSV.parse("h1,h2\na,b\n", headers: true)
p [t[0][LikeH1.new], t[0].header?(LikeH1.new)]

t = CSV.parse("a,b\n1,2\n", headers: [])
p [t.headers, t[0].headers, t.to_a]
t = CSV.parse("1,2,3\n", headers: ["a"])
p [t.headers, t[0][nil]]
t = CSV.parse("1,2\n", headers: "\n")
p [t.headers, t.size, t.to_a]
p CSV::Row.new(["a"], ["1", "2"]).headers
t = CSV.parse("h1\n1,2,3\n4,5\n", headers: true)
p [t.headers, t[0][nil], t[1][nil]]
p [t[1].headers, t[1].to_a]
t = CSV.parse("h1\n1,2\n3,4,5,6\n", headers: true)
p [t[1].headers, t[1].to_a]
t[0]["h9"] = "x"
t[1]["h9"] = "y"
p [t[0].to_a, t[1].to_a]
p CSV::Row.new(["a", "b", "c"], ["1"]).fields

p CSV.parse("h1,h2\n", headers: true).headers[0].frozen?
p CSV.parse("", headers: [+"h1"]).headers[0].frozen?
t = CSV.parse("h1,h2\na,b\n", headers: true)
p t.headers[0].frozen?
begin
  t.headers[0].replace("mut")
rescue => e
  p e.class
end
s = "h1"
CSV::Row.new([s], ["1"])
p s.frozen?
t[0]["h" + "3"] = "x"
p t.headers[2].frozen?
