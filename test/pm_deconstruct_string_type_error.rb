# A non-Array String return from #deconstruct (returned as a handle by the
# method) must box through the handle face so sp_pm_deconstruct_arr raises
# CRuby's TypeError in both case-in arms and match predicate / required forms.
class Bad
  def deconstruct
    "bad"
  end
end

begin
  case Bad.new
  in [x]
    p x
  end
rescue TypeError => e
  p [:case_in, e.class]
end

begin
  r = (Bad.new in [x])
  p r
rescue TypeError => e
  p [:match_pred, e.class]
end

begin
  Bad.new => [x]
  p x
rescue TypeError => e
  p [:match_req, e.class]
end
