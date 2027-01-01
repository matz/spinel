# A lambda or proc called where a variable is written with it: its parameters
# take that call's arguments, as well as those of the variable's other calls.
(expand = ->(name, value) {
  if value.is_a?(Hash)
    value.each { |k, v| expand.call("#{name}-#{k}", v) }
  else
    puts "#{name}=#{value}"
  end
}).call("data", { a: "x", b: { c: 1, d: nil } })

(show = lambda { |s| puts s.inspect }).("one")
show.call(2)

puts (up = proc { |s| s.to_s + "!" })["z"]
puts up.call(1)

class Holder
  def run
    (@f = ->(s) { s.to_s * 2 }).call("ab")
  end
end
puts Holder.new.run

puts ($g = ->(s) { s.to_s + "?" }).call("g")
