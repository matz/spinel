# A send whose name is read out of ENV reaches every method of the receiver, by index or by iteration: a variable's
# name and its value both come from outside the program's text.
class App
  def start = puts("started")
  def other = puts("other")
end
app = App.new
cmd = ARGV[0]
ENV.clear   # (an inherited variable may hold the same name)
ENV["SPINEL_SEND"] = cmd
ENV[cmd] = "1"

print "[] "; app.send(ENV["SPINEL_SEND"])
print "fetch "; app.send(ENV.fetch("SPINEL_SEND"))
print "each "; ENV.each { |k, n| app.send(n) if k == "SPINEL_SEND" }
print "each_pair "; ENV.each_pair { |k, n| app.send(n) if k == "SPINEL_SEND" }
print "each_key "; ENV.each_key { |k| app.send(k) if k == cmd }
print "each_value "; ENV.each_value { |n| app.send(n) if n == cmd }
print "keys "; ENV.keys.each { |k| app.send(k) if k == cmd }
print "values "; ENV.values.each { |n| app.send(n) if n == cmd }
print "values.find "; app.send(ENV.values.select { |n| n == cmd }.first)
print "to_h "; ENV.to_h.each { |k, n| app.send(n) if k == "SPINEL_SEND" }
print "select "; ENV.select { |k, _| k == "SPINEL_SEND" }.each { |_, n| app.send(n) }
print "map "; ENV.map { |k, n| k == "SPINEL_SEND" ? n : "" }.each { |n| app.send(n) unless n.empty? }
print "a Hash of it "; e = ENV.to_h; app.send(e["SPINEL_SEND"])
