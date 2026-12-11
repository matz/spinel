# Reopened MatchData binary operators with 0 or 2 required parameters preserve
# ArgumentError in case/when and boxed/direct operator dispatch, while unmatched
# nil MatchData values keep NilClass behavior.

class MatchData
  def ===
    true
  end

  def ==
    true
  end

  def +
    1
  end

  def -(a, b)
    a
  end
end

m = /a/.match("a")
miss = /z/.match("a")
arr = [m, 1]

begin
  p(case :x; when m then :hit; else :miss; end)
rescue ArgumentError => e
  p [:case_sym, e.class, e.message]
end

begin
  p(case "a"; when m then :hit; else :miss; end)
rescue ArgumentError => e
  p [:case_str, e.class, e.message]
end

begin
  p(m === :x)
rescue ArgumentError => e
  p [:direct_ceq, e.class, e.message]
end

begin
  p(m == :x)
rescue ArgumentError => e
  p [:direct_eq, e.class, e.message]
end

begin
  p(arr[0] == :x)
rescue ArgumentError => e
  p [:boxed_eq, e.class, e.message]
end

begin
  p(arr[0] + 1)
rescue ArgumentError => e
  p [:boxed_plus, e.class, e.message]
end

begin
  p(arr[0] - 1)
rescue ArgumentError => e
  p [:boxed_minus, e.class, e.message]
end

p [:valid_minus, m.-(10, 20)]
p [:nil_case, (case nil; when miss then :hit; else :miss; end)]
p [:nil_eq, miss == nil, miss == :x]
