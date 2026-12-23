class E
  def ===(o) = yield(o)
end
e = [E.new, 2].first
begin
  p(case 5
    in ^e then 1
    else 2
    end)
rescue LocalJumpError => ex
  p ex.class
end
begin
  p([5].grep(e))
rescue LocalJumpError => ex
  p ex.class
end
