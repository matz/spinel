# ENV held in a value that may hold another class: a nil store deletes
# the variable, as ENV#[]= does.
def y(v) = yield(v)
y("s") { |e| e } if ARGV.size > 99
ENV["K16023A"] = "one"
p ENV["K16023A"]
y(ENV) { |e| e }["K16023A"] = nil
p ENV["K16023A"]
p ENV.key?("K16023A")
y(ENV) { |e| e }["K16023B"] = "two"
p ENV["K16023B"]
y(ENV) { |e| e }["K16023B"] = nil
p ENV["K16023B"]
