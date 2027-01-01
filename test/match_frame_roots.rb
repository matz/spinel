def inner(text)
  text =~ /(x)/
  GC.start
  p [$1, $9]
  raise "leave"
end

def outer(text)
  text =~ /(a)(b)(c)(d)(e)(f)(g)(h)(i)/
  begin
    inner("x".dup)
  rescue RuntimeError
    GC.start
    p [$1, $2, $3, $4, $5, $6, $7, $8, $9]
    p [$`, $&, $', $+, Regexp.last_match.string]
  end
end

outer("before-abcdefghi-after".dup)
