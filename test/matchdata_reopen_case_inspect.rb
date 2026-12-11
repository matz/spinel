# Reopened yielding MatchData#== drives !=, case/when, and self === when no
# custom != or === is defined, and p runs reopened MatchData#inspect (with
# dependent defaults and non-String return) only for a non-nil MatchData while
# unmatched nil values run NilClass#inspect.

$md_insp_hits = 0

class MatchData
  def ==(other)
    block_given? ? yield(other) : (other.is_a?(MatchData) || other == self[0] || other == [1] || other == {a: 1})
  end

  def ceq_self(other)
    self === other
  end

  def ne_self(other)
    self != other
  end

  def inspect(a = ($md_insp_hits += 1; self[0]), b = a)
    [a, b]
  end
end

class NilClass
  def inspect
    "NIL_INSP"
  end
end

m1 = /a/.match("a")
m2 = /b/.match("b")
miss = /z/.match("a")
arr = [m1, 1]

p(case m2; when m1 then :hit; else :miss; end)
p(case :x; when m1 then :hit; else :miss; end)
p(case nil; when miss then :nil_hit; else :nil_miss; end)
p [m1 === m2, m1 === :x, m1.ceq_self(m2), m1.ceq_self(:x)]
p [m1 != m2, m1 != :x, m1.ne_self(m2), m1.ne_self(:x), arr[0] != m2, arr[0] != :x]
p [miss != nil, miss != m1]

/z/ =~ "a"
p [
  (case "a"; when m1 then :hit; else :miss; end),
  (case "b"; when m1 then :hit; else :miss; end),
  (case [1]; when m1 then :hit; else :miss; end),
  (case [2]; when m1 then :hit; else :miss; end),
  (case {a: 1}; when m1 then :hit; else :miss; end),
  (case {a: 2}; when m1 then :hit; else :miss; end),
  (case ["a", 1][0]; when m1 then :hit; else :miss; end),
  (case "a"; when $~ then :hit; else :miss; end),
  (case [1]; when $~ then :hit; else :miss; end),
  (case {a: 1}; when $~ then :hit; else :miss; end),
  (case nil; when $~ then :hit; else :miss; end),
]
case "a"; when m1 then p :stmt_str_hit; else p :stmt_str_miss; end
case [1]; when m1 then p :stmt_arr_hit; else p :stmt_arr_miss; end
case {a: 1}; when m1 then p :stmt_hsh_hit; else p :stmt_hsh_miss; end
case "a"; when $~ then p :stmt_nil_str_hit; else p :stmt_nil_str_miss; end
case [1]; when $~ then p :stmt_nil_arr_hit; else p :stmt_nil_arr_miss; end
case {a: 1}; when $~ then p :stmt_nil_hsh_hit; else p :stmt_nil_hsh_miss; end
case nil; when $~ then p :stmt_nil_nil_hit; else p :stmt_nil_nil_miss; end

p /z/.match("a")
p miss
p [:after_nil, $md_insp_hits]
p /a/.match("a")
p m1
p [:after_md, $md_insp_hits]
