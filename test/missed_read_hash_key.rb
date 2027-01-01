# The nil of a Hash read or a String's Regexp read that finds nothing is a key among Strings.
codes = { "x" => "1", "y" => "2" }
p %w[x z x].map { |k| codes[k] }.tally

count = Hash.new(0)
%w[x z y].each { |k| count[codes[k]] += 1 }
p count, count[nil]

files = %w[a.rb b c.rb]
p files.map { |f| f[/\.\w+\z/] }.tally, files.group_by { |f| f[/\.(\w+)\z/, 1] }

log = "GET /a\nbad\nPOST /b\nGET /c\n"
p log.lines.group_by { |l| l[/^[A-Z]+/] }.transform_values(&:size)

# reads that never answer nil here
names = Hash.new("none")
names["a"] = "b"
p %w[a z].map { |k| names[k] }.tally.keys.map(&:upcase)
p %w[apple ant bee].group_by { |w| w[0] }.keys.map(&:upcase)
found = {}
%w[x z].each { |k| (v = codes[k]) && found[v] = k }
p found.keys.map(&:size), %w[x z].map { |k| codes[k] || "-" }.tally
