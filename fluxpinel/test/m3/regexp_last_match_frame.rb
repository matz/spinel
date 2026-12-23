# Regexp.last_match, $~, $1, $&, $`, $', and $+ start as nil in each method
# frame instead of inheriting the caller's match registers, while yielding to
# a block still reads and updates the block's defining frame.

def inner_match
  "abc" =~ /(b)/
end

def read_only_regs
  inner_match
  [Regexp.last_match, $~, $1, $&, $`, $', $+]
end

def conditional_match(name)
  if name.include?("[]")
    name = name.dup
    name.sub!(/\[\]$/, "")
  end
  Regexp.last_match ? Regexp.last_match.pre_match : nil
end

def with_match_and_yield
  before = Regexp.last_match
  "aaa" =~ /(a+)/
  mid = Regexp.last_match[0]
  yield
  [before, mid, Regexp.last_match[0]]
end

def raise_after_match
  "zzz" =~ /(z+)/
  raise "boom"
end

"xyz" =~ /(y)/
p [:before_calls, Regexp.last_match[0], $1]
p [:read_only_regs, read_only_regs]
p [:conditional_no, conditional_match("")]
p [:conditional_yes, conditional_match("item[]")]
p [:after_calls, Regexp.last_match[0], $1]

res = with_match_and_yield do
  p [:in_block_before, Regexp.last_match[0], $1]
  "123" =~ /(2)/
  p [:in_block_after, Regexp.last_match[0], $1]
end
p [:with_match_and_yield, res]
p [:after_yield, Regexp.last_match[0], $1]

begin
  raise_after_match
rescue RuntimeError
  p [:after_rescue, Regexp.last_match[0], $1]
end

def block_param_read(&blk)
  before = Regexp.last_match
  blk.call
  [before, Regexp.last_match]
end

def plain_yield
  yield
end

"foo" =~ /(o+)/
p [:block_param_read, block_param_read { "bar" =~ /(a)/; p [:in_blk_param, Regexp.last_match[0]] }]
p [:after_block_param, Regexp.last_match[0], $1]
p [:plain_yield, plain_yield { Regexp.last_match[0] }]

def param_default_ref(x = $1)
  x
end

def param_default_match(x = ("def" =~ /(e)/; $1))
  x
end

def late_alias_read
  $late_re_alias
end

"xyz" =~ /(y)/
p [:param_default_ref, param_default_ref, $1]
p [:param_default_match, param_default_match, $1]
p [:late_alias_before, late_alias_read]
alias $late_re_alias $~
"xyz" =~ /(y)/
p [:late_alias_after, late_alias_read, Regexp.last_match[0]]

# Unused &blk or & with a non-literal Regexp search preserves caller's $~
def unused_blk_search(s, pat, &blk)
  s.index(pat)
end

def unused_anon_blk_search(s, pat, &)
  s.index(pat)
end

pat = Regexp.new("(q)")
"xyz" =~ /(y)/
p [:unused_blk_search, unused_blk_search("pqr", pat), Regexp.last_match[0], $1]
p [:unused_anon_blk_search, unused_anon_blk_search("pqr", pat), Regexp.last_match[0], $1]
