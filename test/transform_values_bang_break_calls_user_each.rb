class MyH < Hash
  def each; puts "myeach"; super; end
end
m = MyH.new; m[:a] = 1; m[:b] = 2
r = m.transform_values! { |v| break :x if v == 2; v + 1 }
p r, m.to_a
