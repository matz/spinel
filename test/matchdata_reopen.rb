# Reopening MatchData: methods whose C names match lib/sp_re.h
# (to_s, pre_match, string, length, inspect, ...) compile cleanly and
# dispatch ahead of both the $~ register shortcuts and MatchData builtins,
# while an unmatched (nil) MatchData or $~ dispatches as nil.

module MdPrepend
  def post_match
    "prep:" + super
  end
end

class MatchData
  prepend MdPrepend

  def to_s = "md_override"
  def pre_match = "pre_override"
  def string = "str_override"
  def length = 99
  def inspect = "md_inspect"
  def regexp = "re_override"
  def custom = "#{self[0]}|#{captures.join(",")}|#{self.class}"
  def with_block
    yield self[0], self.post_match
  end
  def break_yield
    yield
    "normal"
  end
  alias custom_alias custom
end

/(\w)(\w)/ =~ "xaby"
p $~.to_s
p $~.pre_match
p $~.post_match
p $~.string
p $~.length
p $~.inspect
p $~.regexp
p $~.custom
p $~.custom_alias
p($~.with_block { |a, b| "#{a}+#{b}" })
p $~&.to_s
p $~
puts $~
p "#{$~}"

m = /(\w)(\w)/.match("xaby")
p m.to_s
p m.pre_match
p m.post_match
p m.string
p m.length
p m.inspect
p m.regexp
p m.custom
p m.custom_alias
p(m.with_block { |a, b| "#{a}+#{b}" })
r_sn_brk = m&.break_yield { break :stopped }
r_dir_brk = m.break_yield { break :stopped }
r_sn_ok = m&.break_yield { 1 }
p [r_sn_brk, r_dir_brk, r_sn_ok.upcase, r_sn_brk.to_s]
p m&.to_s
p m
puts m
p "#{m}"

# Boxed MatchData and nil in the same container
arr = [m, /zzz/.match("abc")]
p arr[0].to_s
p arr[1].to_s
p arr[0].custom
begin
  arr[1].custom
rescue NoMethodError => e
  p e.class
end

# Unmatched $~ and MatchData (nil): must dispatch as NilClass, not MatchData
/zzz/ =~ "abc"
p $~.to_s
p $~.inspect
p $~&.to_s
p $~
puts $~
p "#{$~}"
begin
  $~.pre_match
rescue NoMethodError => e
  p e.class
end
begin
  $~.custom
rescue NoMethodError => e
  p e.class
end

miss = /zzz/.match("abc")
p miss.to_s
p miss.inspect
p miss&.to_s
p miss&.break_yield { break :stopped }
begin
  miss.break_yield { break :stopped }
rescue NoMethodError => e
  p e.class
end
p miss
begin
  miss.length
rescue NoMethodError => e
  p e.class
end
begin
  miss.custom
rescue NoMethodError => e
  p e.class
end

# case/when nil against unmatched MatchData when MatchData does not reopen == / ===
p(case nil; when miss then :hit; else :miss; end)
case nil
when miss
  p :stmt_nil_hit
else
  p :stmt_nil_miss
end
