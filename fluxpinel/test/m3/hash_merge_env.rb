# merge and update take ENV
ENV["ZZ"] = "1"
p({"a" => "b"}.merge(ENV)["ZZ"])
p({}.update(ENV)["ZZ"])
# and a to_hash that the program gives ENV
def ENV.to_hash = { "q" => 1 }
p({}.merge(ENV), { "a" => 2 }.update(ENV), {}.merge({ "b" => 3 }, ENV))
