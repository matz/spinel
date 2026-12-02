S = Struct.new(:items)
p S.new([5]).dig(:items, [0, "x"][0])
p S.new([5]).dig(:items, [-1, "x"][0])
p S.new([5]).dig(:items, [3, "x"][0])
p S.new([5.5]).dig(:items, [0, "x"][0])
p S.new(["s"]).dig(:items, [0, "x"][0])
p S.new([5, "y"]).dig(:items, [1, "x"][0])
p S.new({0 => 5}).dig(:items, [0, "x"][0])
p S.new({"x" => 5}).dig(:items, [0, "x"][1])
begin
  p S.new([5]).dig(:items, [0, "x"][1])
rescue TypeError => e
  p e.message
end
T = Struct.new(:s)
p T.new(S.new([5])).dig(:s, :items, [0, "x"][0])
p S.new([[7]]).dig(:items, [0, "x"][0], [0, "x"][0])
