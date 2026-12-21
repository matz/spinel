# An instance variable in a method of a `class X < Struct` base, run on the
# Struct that X.new makes: CRuby prints 2, 5 and "p".
class Opts < Struct
  def memo = (@memo ||= members.size)
end

class ReqOpts < Opts.new(:timeout, :proxy); end
r = ReqOpts.new(5, "p")
p r.memo, r.timeout, r.proxy
