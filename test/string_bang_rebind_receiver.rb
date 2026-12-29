# String bang transforms read the captured original handle after argument
# evaluation and conversion, preserving in-place mutations and ignoring
# variable rebinding.
class Repl
  def initialize(cb) = @cb = cb
  def to_str = @cb.call
end

s = +"banana"; a = s
s.gsub!("a", (s = +"zzz"; "o"))
p [:direct_gsub_stmt, a, s]

s = +"banana"; a = s
s.gsub!("a", (a << "a"; s = +"zzz"; "o"))
p [:direct_gsub_mut, a, s]

s = +"banana"; a = s
r = Repl.new(-> { s = +"zzz"; "o" })
s.gsub!("a", r)
p [:stmt_gsub_rebind, a, s]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "o" })
s.gsub!("a", r)
p [:stmt_gsub_mut, a, s]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "o" })
s.sub!("a", r)
p [:stmt_sub_mut, a, s]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "o" })
s.tr!("a", r)
p [:stmt_tr_mut, a, s]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "o" })
s.tr_s!("a", r)
p [:stmt_trs_mut, a, s]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "a" })
s.delete!(r)
p [:stmt_del_mut, a, s]

s = +"baaaana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "a" })
s.squeeze!(r)
p [:stmt_sq_mut, a, s]

s = +"banana!"; a = s
r = Repl.new(-> { a << "!"; s = +"zzz"; "!" })
s.chomp!(r)
p [:stmt_chomp_mut, a, s]

s = +"banana"; a = s
r = Repl.new(-> { a << "x"; s = +"zzz"; "ba" })
s.delete_prefix!(r)
p [:stmt_dp_mut, a, s]

s = +"banana"; a = s
r = Repl.new(-> { a << "x"; s = +"zzz"; "ax" })
s.delete_suffix!(r)
p [:stmt_ds_mut, a, s]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "o" })
res = s.gsub!("a", r)
p [:expr_gsub_mut, res, a, s, res.equal?(a)]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "o" })
res = s.sub!("a", r)
p [:expr_sub_mut, res, a, s, res.equal?(a)]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "o" })
res = s.tr!("a", r)
p [:expr_tr_mut, res, a, s, res.equal?(a)]

s = +"banana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "a" })
res = s.delete!(r)
p [:expr_del_mut, res, a, s, res.equal?(a)]

s = +"baaaana"; a = s
r = Repl.new(-> { a << "a"; s = +"zzz"; "a" })
res = s.squeeze!(r)
p [:expr_sq_mut, res, a, s, res.equal?(a)]

s = +"banana"; a = s
r = Repl.new(-> { a << "x"; s = +"zzz"; "z" })
res = s.squeeze!(r)
p [:expr_sq_nomatch, res, a, s]

s = +"banana!"; a = s
r = Repl.new(-> { a << "!"; s = +"zzz"; "!" })
res = s.chomp!(r)
p [:expr_chomp_mut, res, a, s, res.equal?(a)]

fs = "banana".freeze
log = []
r = Repl.new(-> { log << :ran; "o" })
begin
  fs.gsub!("a", r)
rescue FrozenError
  p [:frozen_gsub, log]
end
