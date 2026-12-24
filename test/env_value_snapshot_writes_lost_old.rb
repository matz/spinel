def m(env = ENV)
  env["K2"] = "b"
  env["K2"]
end
p m
x = ENV
x["K3"] = "c"
p ENV["K3"]
p x.equal?(ENV)
def pick(f) = f ? ENV : {"K1" => "z"}
h = pick(true)
h["K4"] = "d"
p ENV["K4"]
