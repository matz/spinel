class Box
  attr_accessor :x
  def x=(v)
    @x = v.upcase
  end
end

b = Box.new
r1 = (b.x = ("hel" + "lo"))
puts "setter:#{r1}:#{b.x}"

arr = [+"bb", +"a", +"ccc"]
r2 = arr.reduce { |acc, s| acc.length >= s.length ? acc : s }
r3 = arr.reduce(+"") { |acc, s| acc + s + "-" }
r4 = arr.each.with_index.inject(+"") { |acc, (s, i)| acc + "#{i}:#{s}," }
puts "reduce:#{r2}:#{r3}:#{r4}"

m1 = arr.min { |a, b| a.length <=> b.length }
m2 = arr.max { |a, b| a.length <=> b.length }
puts "minmax:#{m1}:#{m2}:#{m1.equal?(arr[1])}:#{m2.equal?(arr[2])}"

h1 = { "alpha" => +"one", "beta" => +"two", "gamma" => +"three" }
h1.select! { |k, v| k.start_with?("a", "g") && (v << "!"; true) }
puts "hselect:#{h1.keys.join(",")}:#{h1.values.join(",")}"

s6 = +"hi"
t1 = s6.tap { |x| x << "!" }
t2 = s6.then { |x| x << "?"; x.length }
s6.tap { |x| x << "." }
puts "tapthen:#{t1}:#{t2}:#{s6}:#{t1.equal?(s6)}"
