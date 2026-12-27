require "ostruct"
class Req
  def name = "req"
end
def call(o, m, *a) = o.send(m, *a)
def show
  p yield
rescue NoMethodError, ArgumentError, FrozenError => e
  puts "#{e.class}: #{e.message.sub(/0x\h+/, "0x")}"
end
os = OpenStruct.new(name: "mine", age: 3)
l = [Req.new, os, nil]
i = ARGV.size + 1
show { call(l[i], (ARGV[0] || "nope").to_sym) }
show { call(l[i], (ARGV[0] || "age").to_sym, 1) }
show { call(l[i], (ARGV[0] || "age=").to_sym, 9) }
show { os.age }
show { call(l[i], (ARGV[0] || "fresh=").to_sym, "new") }
show { os.fresh }
show { l[i].send((ARGV[0] || "age")) }
show { l[i].public_send((ARGV[0] || "nope").to_sym) }
show { l[i].__send__((ARGV[0] || "age").to_sym) }
show { call(l[i + 1], (ARGV[0] || "age").to_sym) }
os.freeze
show { call(l[i], (ARGV[0] || "age=").to_sym, 10) }
show { call(l[i], (ARGV[0] || "age").to_sym) }
